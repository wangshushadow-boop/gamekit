extends RefCounted
# 只生成绘制帧。输入确认、背包、命中和碰撞始终读取服务端状态。
var config:Dictionary={}
var samples:Dictionary={}
var last_pose:Dictionary={}
var pending:Array=[]
var held_flags:=0
var rules:Array=[]
var admission:=NautilusBridge.new()
var preview_stance:=0
var preview_aim:=false
var airborne:=false


func update_permissions(packet:Dictionary,_height:float,motion=null)->void:
	rules=packet.action_gates
	admission.set_prediction_gates(rules,packet.pose_gates)
	airborne=packet.preview_airborne
	# 确认帧成为新基线；按原输入顺序重放，前一个被否决的动作不影响后一个。
	var outstanding:=pending
	pending=[]
	for cmd in outstanding:
		var previous_air:bool=cmd.get("air",false)
		if int(cmd.input_key) in [4,18,21,28]:
			# 位移事件只有一个原始命令，准入变化时更新它，而非创建第二次起跳。
			cmd.key=cmd.input_key
			var motion_decision:=decision(cmd,airborne)
			var accepted:bool=int(motion_decision.row)>=0
			if motion!=null:motion.set_admitted(int(cmd.seq),accepted)
			cmd.action=cmd.input_key if accepted else 0
			cmd.air=int(cmd.input_key)==28 and motion_decision.in_air
			cmd.merge(motion_decision,true)
			pending.append(cmd)
			continue
		var prediction:=decision(cmd,airborne)
		var row:int=prediction.row
		if cmd.key!=0 and (row<0 or (cmd.has("preview") and cmd.preview[1]!=rules[row][1]) or (cmd.key==28 and previous_air!=prediction.in_air)):
			if motion!=null:motion.set_admitted(int(cmd.seq),false)
			if not cmd.changed and cmd.input_key not in [28,4]:continue
			cmd=cmd.duplicate()
			cmd.key=0
			cmd.action=0
			for field in ["preview","distance","clip","air"]:cmd.erase(field)
			prediction=decision(cmd,airborne)
		elif cmd.has("preview"):cmd.preview=rules[row]
		cmd.merge(prediction,true)
		pending.append(cmd)

func decision(cmd:Dictionary,in_air:bool)->Dictionary:
	return admission.predict_action(pending,cmd.key,cmd.raw_flags,cmd.moving,in_air,cmd.time,config.prepare_s,config.heavy_s,config.charge_s)


func cancel()->void:
	pending.clear()
	held_flags=0
	preview_stance=0
	preview_aim=false


func record(id:int,fighter:Dictionary,tick:int,now:float)->void:
	var old:Dictionary=samples.get(id,{})
	var attack:Dictionary=fighter.attack
	var rate:=0.0
	if not old.is_empty() and tick>old.tick and old.serial==attack.serial and old.clip==attack.animation and old.stage==attack.stage:
		rate=maxf(0.,(float(attack.pose_phase)-float(old.phase))/((tick-int(old.tick))*.02))
	elif attack.stage in [2,3,4]:
		rate=1./maxf(.02,attack.duration_s)
	old.erase("previous")
	var dodge_s:=float(config.get("step_s" if fighter.stance==5 else "roll_s",1.))
	var switch_s:=float(config.get("switch_s",1.))
	if not old.is_empty():
		if fighter.dodge_phase>=0 and old.fighter.stance==fighter.stance and old.fighter.dodge_phase<=fighter.dodge_phase:
			dodge_s=old.dodge_s
		if old.fighter.quickbar.phase>=0 and old.fighter.quickbar.phase<=fighter.quickbar.phase:switch_s=old.switch_s
	samples[id]={"time":now,"tick":tick,"serial":attack.serial,"clip":attack.animation,"stage":attack.stage,
		"dodge_s":dodge_s,"switch_s":switch_s,
		"phase":attack.pose_phase,"rate":rate,"flags":fighter.input_flags,"fighter":fighter,"previous":old}

func confirm(reliable_ack:int,motion_ack:int=0)->void:
	for i in range(pending.size()-1,-1,-1):
		var cmd:Dictionary=pending[i]
		if cmd.seq<=(motion_ack if cmd.continuous else reliable_ack):pending.remove_at(i)


func input(seq:int,action:int,flags:int,direction:Vector3,packet:Dictionary,state:Dictionary,now:float,motion,item:int=0)->void:
	if config.is_empty():return
	var changed:=(flags^held_flags)&(1|2|4|16|32)
	held_flags=flags
	var key:=24 if item or action in [24,25,26,27] else action
	var in_air:bool=motion.is_airborne() if motion!=null and not motion.prediction_state.is_empty() else airborne
	var command:={"key":key,"input_key":key,"seq":seq,"time":now,"raw_flags":flags,"direction":direction,
		"moving":not direction.is_zero_approx(),"continuous":action==0 and changed==0}
	command.merge(decision(command,in_air))
	var row:int=command.row
	var aiming:bool=(int(command.flags)&16)!=0
	command.changed=changed!=0 or preview_stance!=command.stance or preview_aim!=aiming
	preview_stance=command.stance
	preview_aim=aiming
	# 离散运动动作保留原命令，拒绝的跳跃按键也由 C++ 消费。
	if key in [4,18,21,28] and motion!=null:
		var native_action:Dictionary={"seq":seq,"key":key,"admitted":row>=0,"direction":direction}
		if key in [18,21]:
			native_action.duration=config.step_s if key==21 else config.roll_s
			native_action.distance=config.step_m if key==21 else config.roll_m
			native_action.curve=PackedFloat64Array(config.curve)
		motion.queue_action(native_action,config,now)
	if action==0 and not command.changed:return
	if row<0:
		if not command.changed and action not in [28,4,18,21]:return
		action=0
	command.action=action
	command.key=key if action!=0 else 0
	if action in [18,21]:
		# 闪避参数与进度只存在于 native motion 事件和权威状态。
		pass
	elif action in [22,23,30,31,3,20,29,32]:
		command.preview=rules[row]
	elif action in [24,25,26,27] or (item and action!=0):
		var target:int=item if item else int(packet.slots[action-24])
		for pair in packet.switch_clips:
			if int(pair[0])==target:command.clip=pair[1]
		if not command.has("clip"):return
		command.duration=config.switch_s
	elif action in [28,4]:
		command.air=action==28 and command.in_air
	elif action!=0:return

	pending.append(command)

func charge_allowed(flags:int,direction:Vector3,now:float,motion)->bool:
	if config.is_empty() or not (flags&8) or motion.is_airborne():return false
	var cmd:Dictionary={"key":28,"raw_flags":flags,"moving":not direction.is_zero_approx(),"time":now}
	return int(decision(cmd,false).row)>=0

func continued(source:Dictionary,sample:Dictionary,dt:float)->Dictionary:
	var f:=source.duplicate()
	f.attack=source.attack.duplicate()
	f.quickbar=source.quickbar.duplicate()
	if sample.is_empty():return f
	# 快照中断时有界外推，不能自行进入下一阶段或生成命中。
	dt=clampf(dt,0.,.12)
	if f.dodge_phase>=0:f.dodge_phase=minf(1.,f.dodge_phase+dt/float(sample.dodge_s))
	if f.quickbar.phase>=0:f.quickbar.phase=minf(1.,f.quickbar.phase+dt/float(sample.switch_s))
	if f.attack.pose_phase>=0:f.attack.pose_phase=minf(1.,f.attack.pose_phase+dt*float(sample.rate))
	if f.attack.stage in [5,6]:
		f.attack.attack_charge_phase=minf(1.,f.attack.attack_charge_phase+dt/float(config.charge_s))
	if f.attack.jump_charge_phase>0 and int(sample.flags)&8 and f.height<=.01:f.attack.jump_charge_phase=minf(1.,f.attack.jump_charge_phase+dt/float(config.jump_s))
	return f

func preview(f:Dictionary,cmd:Dictionary,now:float)->void:
	var age:=clampf(now-float(cmd.time),0.,.25)
	var action:int=cmd.action
	if cmd.changed:
		f.bow_aim=(int(cmd.flags)&16)!=0
		if f.stance in [0,1,2,3]:f.stance=cmd.stance
		if cmd.stance==3:f.attack.stage=0
	if action in [18,21]:
		f.attack.stage=0
		return
	if cmd.has("preview"):
		var sample:=admission.sample_attack(cmd.row,maxf(0.,now-float(cmd.time)),cmd.elapsed,config.prepare_s,config.heavy_s)
		f.attack.stage=sample.stage
		f.attack.animation=rules[sample.row][1]
		f.attack.projectile=bool(cmd.preview[16])
		f.attack.pose_phase=sample.pose
		f.attack.attack_charge_phase=sample.charge
	elif cmd.has("clip"):
		f.quickbar.phase=minf(.49,age/float(cmd.duration))
		f.switch_animation=cmd.clip
	elif action==4:
		f.attack.stage=0


func draw(frame,dt:float,now:float,motion_tracks:Dictionary={})->Dictionary:
	var state:Dictionary=frame.state
	if config.is_empty():return state
	var rendered:=state.duplicate()
	rendered.combat_actors={}
	var local:Dictionary=state.actors[0]
	for id in state.combat_actors:
		var current:Dictionary=state.combat_actors[id]
		var sample:Dictionary=samples.get(id,{})
		var elapsed:=now-float(sample.get("time",now))
		var track=frame.remote_tracks.get(id)
		var realtime=motion_tracks.get(id)
		if realtime!=null and realtime.samples.size()>=2 and now-realtime.last_arrival<=.25:track=realtime
		if track!=null and track.playback>=0 and not sample.is_empty():
			# 远端骨骼与脚底读取同一服务端时刻，离场或取消不会提前播放。
			if track.playback<float(sample.tick)*.02 and not sample.previous.is_empty():sample=sample.previous
			elapsed=track.playback-float(sample.tick)*.02
		var f:=continued(sample.get("fighter",current),sample,elapsed)
		var confirmed_stage:int=f.attack.stage
		f.world_origin=current.world_origin
		if id==local.id:
			for cmd in pending:
				if now-float(cmd.time)<=.4:preview(f,cmd,now)
			if frame.timeline.predictor!=null and not frame.timeline.prediction_state.is_empty():
				frame.timeline.advance_to(now)
				f.height=frame.timeline.predicted_height()
				f.attack.jump_charge_phase=frame.timeline.predicted_charge()
				f.dodge_phase=frame.timeline.dodge_phase()
				if f.dodge_phase>=0.:
					f.stance=5 if int(frame.timeline.prediction_state.dodge_command)==21 else 4
					f.attack.evade_direction=frame.timeline.prediction_state.dodge_direction
					f.attack.stage=0
				elif f.stance in [4,5]:f.stance=frame.timeline.intent.stance if int(frame.timeline.intent.stance)<4 else 0
			rendered.attack=f.attack
			rendered.stance=f.stance
			rendered.height=f.height
		# 同一动作的确认帧从当前姿势接续，新的实例、受击或取消立即采用权威状态。
		var old:Dictionary=last_pose.get(id,{})
		if id!=local.id and not old.is_empty() and old.stance==f.stance and f.dodge_phase>=0 and old.dodge>=0 and old.dodge-f.dodge_phase<.45:
			f.dodge_phase=maxf(old.dodge,f.dodge_phase)
		if not old.is_empty() and old.clip==f.attack.animation and old.stage==f.attack.stage and (old.serial==f.attack.serial or old.predicted) and old.pose-f.attack.pose_phase<.35:
			f.attack.pose_phase=maxf(old.pose,f.attack.pose_phase)
		last_pose[id]={"stance":f.stance,"dodge":f.dodge_phase,"clip":f.attack.animation,"stage":f.attack.stage,"serial":f.attack.serial,
			"pose":f.attack.pose_phase,"predicted":f.attack.stage!=confirmed_stage}
		if id==local.id:rendered.dodge_phase=f.dodge_phase
		rendered.combat_actors[id]=f
	return rendered
