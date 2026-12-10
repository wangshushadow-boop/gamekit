extends RefCounted
# 只保存网络输入、确认与显示纠偏。所有动作及物理状态由独立 C++ 角色实例推进。
const DATA=preload("res://ui/tuning_data.gd")
var predictor:NautilusBridge
var prediction_state:Dictionary={}
var pending:Array[Dictionary]=[]
var foot:=Vector3.ZERO
var facing:=Vector3.FORWARD
var movement:=Vector3.ZERO
var held_flags:=0
var aim_input:Array=[]
var correction:=Vector3.ZERO
var actor_id:=-1
var body_radius:=.32
var body_height:=1.8
var step_s:=NautilusBridge.motion_step_seconds()
var failed:=false
var last_confirmed:=-1.0
var predicted_time:=-1.0
var confirmed_tick:=-1
var movement_ack:=-1
var reliable_ack:=-1
var rules_revision:=0
var rules_root:DirAccess
var rule_files:Dictionary={}
# 远端只保存实际采样，绝不运行本地动作或物理模拟。
var samples:Array=[]
var playback:=-1.0
var last_arrival:=-1.0
var jitter:=0.0
var sample_interval:=0.04

func configure(map:Dictionary)->bool:
	predictor=NautilusBridge.new()
	if predictor.motion_scene_start(float(map.radius),float(map.gravity),map.terrain,map.scenery,map.resources)!=0:return false
	body_radius=float(map.player_radius)
	prediction_state.clear()
	confirmed_tick=-1
	last_confirmed=-1.
	if rules_root and predictor.motion_scene_load_rules(rules_root.get_current_dir(),rules_revision)!=0:return false
	return true

func load_rules(root:String,revision:int)->bool:
	if predictor==null or revision<=0:return false
	if predictor.motion_scene_load_rules(root,revision)!=0:return false
	rules_revision=revision
	prediction_state.clear()
	return true

func sync_rules(packet:Dictionary)->bool:
	var revision:=int(packet.get("rules_revision",0))
	if revision<=0 or revision<rules_revision:return false
	if revision==rules_revision:return true
	if not packet.get("live_rules") is Dictionary:return false
	# 原生规则由与权威端相同的 YAML 加载器解析；不把动作参数展开成脚本公式。
	var next:=rule_files.duplicate()
	for key in packet.live_rules:
		if key=="world.yaml" or key=="combat.yaml" or str(key).begins_with("templates/"):
			next[key]=str(packet.live_rules[key]).hex_decode().get_string_from_utf8()
	var directory:=DATA.stage(preload("res://data_paths.gd").data_root(),next)
	if directory==null or not load_rules(directory.get_current_dir(),revision):return false
	rules_root=directory
	rule_files=next
	return true

func update_scene(buildings:Array,actors:Array)->bool:
	return predictor!=null and predictor.motion_scene_update(buildings,actors)==0

func read_state(value:Dictionary)->bool:
	if value.is_empty():
		failed=true
		push_error("Nautilus 共享角色模拟失败")
		return false
	prediction_state=value
	foot=value.foot
	facing=value.f
	return true

func integrate_to(target:float)->void:
	if predictor==null or prediction_state.is_empty() or failed:return
	while predicted_time+step_s<=target+0.00000001:
		if not read_state(predictor.motion_scene_actor_step(body_radius,body_height)):return
		predicted_time+=step_s

func advance_to(now:float)->void:
	if last_confirmed<0 or failed:return
	var old_time:=predicted_time
	integrate_to(minf(now,last_confirmed+.25))
	correction*=exp(-22.0*maxf(0.,predicted_time-old_time))

func aim(camera:Vector3,direction:Vector3,now:float)->void:
	advance_to(now)
	aim_input=[camera,direction]
	if predictor!=null and not prediction_state.is_empty():
		predictor.motion_scene_actor_aim(camera,direction)

func apply_event(event:Dictionary,continuous:bool,discrete:bool)->void:
	if failed or predictor==null or prediction_state.is_empty():return
	var command:int=int(event.command) if discrete else 0
	var item:int=int(event.item) if discrete else 0
	if not continuous and command==0 and item==0:return
	if predictor.motion_scene_actor_input(event.move,event.face,int(event.flags),command,int(event.target),item,continuous)!=0:
		failed=true
		push_error("Nautilus 共享角色输入失败")

func input(seq:int,move:Vector3,face:Vector3,flags:int,now:float,command:int=0,target:int=0,item:int=0)->void:
	advance_to(now)
	if item==0:
		held_flags=flags
		movement=move
	if pending.size()>=256:
		failed=true
		return
	var event:Dictionary={"seq":seq,"time":now,"move":move,"face":face,"flags":flags,
		"command":command,"target":target,"item":item,"continuous":item==0,"discrete":command!=0 or item!=0}
	pending.append(event)
	apply_event(event,bool(event.continuous),bool(event.discrete))

func confirm(id:int,origin:Vector3,ack:int,action_ack:int,tick:int,now:float,snapshot:String,revision:int)->bool:
	if revision!=rules_revision:return false
	if id==actor_id and tick<=confirmed_tick:return true
	advance_to(now)
	var old:=foot+correction
	var changed_actor:=actor_id!=id
	var hard_reset:=changed_actor or prediction_state.is_empty() or origin.distance_to(foot)>3.
	var phase:=0. if changed_actor or predicted_time<0. else fposmod(now-predicted_time,step_s)
	if changed_actor:
		pending.clear()
		aim_input.clear()
		movement_ack=-1
		reliable_ack=-1
	movement_ack=maxi(movement_ack,ack)
	reliable_ack=maxi(reliable_ack,action_ack)
	# 仅完整同 tick 权威角色快照可以确认输入。连续与离散部分分别消除。
	for i in range(pending.size()-1,-1,-1):
		var event:Dictionary=pending[i]
		event.continuous=bool(event.continuous) and int(event.seq)>movement_ack
		event.discrete=bool(event.discrete) and int(event.seq)>reliable_ack
		if not event.continuous and not event.discrete:pending.remove_at(i)
	if predictor.motion_scene_restore_actor(revision,snapshot)!=0:return false
	failed=false
	if not read_state(predictor.motion_scene_actor_frame()):return false
	if aim_input.size()==2:predictor.motion_scene_actor_aim(aim_input[0],aim_input[1])
	if int(prediction_state.combat.id)!=id:return false
	actor_id=id
	confirmed_tick=tick
	last_confirmed=now
	# 固定步相位和有限重放窗口保留；不在脚本中重新判定动作许可或改写动作时钟。
	var replay_start:=now if pending.is_empty() else maxf(now-.25,float(pending.front().time))
	var boundary:=now-phase
	predicted_time=boundary-ceilf(maxf(0.,boundary-replay_start)/step_s)*step_s
	for event in pending:
		integrate_to(maxf(replay_start,minf(now,float(event.time))))
		apply_event(event,bool(event.continuous),bool(event.discrete))
	integrate_to(now)
	correction=Vector3.ZERO if hard_reset else (old-foot).limit_length(.45)
	return not failed

func display(now:float)->Vector3:
	advance_to(now)
	return foot+correction

# 播放时钟随服务器 tick 推进。突发到包时只改变播放速率，绝不倒放。
func push(tick:int,poses:Dictionary,now:float)->void:
	var t:=tick*step_s
	if not samples.is_empty():
		var gap:=t-float(samples.back()[0])
		if gap<=0:return
		jitter=lerpf(jitter,absf((now-last_arrival)-gap),.15)
		sample_interval=lerpf(sample_interval,minf(gap,.24),.35)
	if playback<0 or t-playback>.6:playback=t-.10
	last_arrival=now
	samples.append([t,poses])
	if samples.size()>20:samples.pop_front()

func render_time(dt:float)->float:
	if samples.is_empty():return 0
	var newest:float=samples.back()[0]
	var delay:=clampf(maxf(.10,sample_interval)+2*jitter,.10,.24)
	playback=minf(newest,playback+dt*clampf(1+(newest-playback-delay)*3,.8,1.2))
	while samples.size()>2 and float(samples[1][0])<=playback:samples.pop_front()
	if samples.size()<2:return 0
	return clampf((playback-float(samples[0][0]))/(float(samples[1][0])-float(samples[0][0])),0,1)
