extends RefCounted
# 只生成绘制帧。输入确认、背包、命中和碰撞始终读取服务端状态。
var config:Dictionary={}
var samples:Dictionary={}
var last_pose:Dictionary={}
var pending:Array=[]
var held_flags:=0
var permitted:Dictionary={}
var preview_flags:=0
var airborne:=false
var snapshot_above_ground:=false
var transition_seq:=0
var confirmed_seq:=0

func update_permissions(packet:Dictionary,height:float)->void:
	permitted.clear()
	for row in packet.action_preview:permitted[int(row[0])]=row
	preview_flags=int(packet.preview_flags)
	airborne=packet.preview_airborne
	snapshot_above_ground=height>0
	for i in range(pending.size()-1,-1,-1):
		var cmd:Dictionary=pending[i]
		cmd.flags=int(cmd.flags)&preview_flags
		if cmd.key!=0 and (not permitted.has(cmd.key) or (cmd.has("preview") and cmd.preview!=permitted[cmd.key])):
			pending.remove_at(i)
func cancel()->void:
	pending.clear()
	held_flags=0
	transition_seq=confirmed_seq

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

func confirm(ack:int,now:float)->void:
	confirmed_seq=maxi(confirmed_seq,ack)
	while not pending.is_empty() and pending.front().seq<=ack:
		pending.pop_front()
	while not pending.is_empty() and now-float(pending.front().time)>0.4:pending.pop_front()

func input(seq:int,action:int,flags:int,direction:Vector3,packet:Dictionary,state:Dictionary,now:float,motion,item:int=0)->void:
	if config.is_empty():return
	var changed:=(flags^held_flags)&(1|2|4|16|32)
	held_flags=flags
	if action==0 and changed==0:return
	var key:=24 if item or action in [24,25,26,27] else action
	# 本机改变了状态、但还没有对应的准入快照时，后续输入正常发送并等待确认。
	var fresh:bool=transition_seq<=confirmed_seq and (state.height>0)==snapshot_above_ground
	var allowed_flags:=preview_flags if fresh else 0
	var input_mask:=2
	if state.primary_binding.kind==2:input_mask|=32
	if state.secondary_binding.kind==2:input_mask|=4
	var new_pose_input:bool=((flags^int(state.input_flags))&input_mask)!=0
	if not fresh or new_pose_input or not permitted.has(key):
		if changed==0:return
		action=0
	var command:={"seq":seq,"time":now,"action":action,"flags":flags&allowed_flags,"changed":changed,"direction":direction}
	command.key=key if action!=0 else 0
	if action in [18,21]:
		command.duration=config.step_s if action==21 else config.roll_s
		command.distance=float(config.step_m if action==21 else config.roll_m)*state.surface_scale
		command.curve=config.curve
	elif action in [22,23,30,31,3,20,29,32]:
		var channel:=int(action in [29,30,31,32])
		command.preview=permitted[key]
		var binding:Dictionary=state.secondary_binding if channel else state.primary_binding
		command.projectile=binding.info.get("projectile",false)
		if action in [23,31] and not command.projectile and state.attack.animation==command.preview[1]:
			command.pose_start=maxf(0.,state.attack.pose_phase)
	elif action in [24,25,26,27] or (item and action!=0):
		var target:int=item if item else int(packet.slots[action-24])
		for pair in packet.switch_clips:
			if int(pair[0])==target:command.clip=pair[1]
		if not command.has("clip"):return
		command.duration=config.switch_s
	elif action in [28,4]:
		command.air=action==28 and airborne
		command.speed=lerpf(config.jump_min,config.jump_max,state.attack.jump_charge_phase) if not command.air else float(config.jump_max)
		command.gravity=config.gravity
	elif action!=0:return
	if command.has("distance"):
		if direction.is_zero_approx():command.direction=-Vector3(state.actors[0].f)
		motion.start_profile(command,now)
	elif (action==4 and not command.air) or (action==28 and command.air):
		motion.start_profile(command,now)
	if action!=0 and not (action==28 and not command.air):transition_seq=seq
	pending.append(command)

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
		var flags:int=cmd.flags
		var guard:bool=(flags&(32|4))!=0
		f.bow_aim=(flags&16)!=0
		if guard and not str(f.guard_animation).is_empty():f.stance=3
		elif f.stance==3:f.stance=0
		if f.stance in [0,1,2]:f.stance=2 if flags&2 else (1 if flags&1 and not cmd.direction.is_zero_approx() else 0)
	if action in [18,21]:
		var t:=clampf(age/float(cmd.duration),0.,1.)
		var dir:Vector3=cmd.direction
		f.stance=5 if action==21 else 4
		f.attack.stage=0
		f.attack.evade_direction=dir
		f.dodge_phase=t
		return
	if cmd.has("preview"):
		var preparing:=action in [22,30]
		f.attack.stage=5 if preparing else 2
		f.attack.animation=cmd.preview[1]
		f.attack.projectile=cmd.projectile
		f.attack.pose_phase=minf(1.,cmd.get("pose_start",0.)+minf(.25,age/maxf(.02,float(cmd.preview[2]))))
		f.attack.attack_charge_phase=f.attack.pose_phase if preparing else 0.
	elif cmd.has("clip"):
		f.quickbar.phase=minf(.49,age/float(cmd.duration))
		f.switch_animation=cmd.clip
	elif action==28 and not cmd.air:
		f.attack.jump_charge_phase=minf(1.,age/float(config.jump_s))
	elif (action==4 and not cmd.air) or (action==28 and cmd.air):
		var rise:=maxf(0.,cmd.speed*age-.5*cmd.gravity*age*age)
		f.height+=rise
		f.attack.jump_charge_phase=0.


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
			rendered.attack=f.attack
			rendered.stance=f.stance
		# 同一动作的确认帧从当前姿势接续，新的实例、受击或取消立即采用权威状态。
		var old:Dictionary=last_pose.get(id,{})
		if not old.is_empty() and old.stance==f.stance and f.dodge_phase>=0 and old.dodge>=0 and old.dodge-f.dodge_phase<.45:
			f.dodge_phase=maxf(old.dodge,f.dodge_phase)
		if not old.is_empty() and old.clip==f.attack.animation and old.stage==f.attack.stage and (old.serial==f.attack.serial or old.predicted) and old.pose-f.attack.pose_phase<.35:
			f.attack.pose_phase=maxf(old.pose,f.attack.pose_phase)
		last_pose[id]={"stance":f.stance,"dodge":f.dodge_phase,"clip":f.attack.animation,"stage":f.attack.stage,"serial":f.attack.serial,
			"pose":f.attack.pose_phase,"predicted":f.attack.stage!=confirmed_stage}
		if id==local.id:rendered.dodge_phase=f.dodge_phase
		rendered.combat_actors[id]=f
	return rendered
