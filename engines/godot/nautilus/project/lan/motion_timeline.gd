extends RefCounted
# 本机预测按整数模拟 tick 重放。脚本只维护输入、已知世界历史、确认与显示纠偏。
const DATA=preload("res://ui/tuning_data.gd")
const MAX_AHEAD_TICKS:=12
const MAX_PENDING:=256
var history=preload("world_history.gd").new()
var predictor:NautilusBridge
var prediction_state:Dictionary={}
var pending:Array[Dictionary]=[]
var foot:=Vector3.ZERO
var facing:=Vector3.FORWARD
var movement:=Vector3.ZERO
var held_flags:=0
var correction:=Vector3.ZERO
var actor_id:=-1
var step_s:=NautilusBridge.motion_step_seconds()
var failed:=false
var next_step_time:=-1.0
var predicted_tick:=-1
var confirmed_tick:=-1
var movement_ack:=-1
var reliable_ack:=-1
var aim_resolved:=-1
var rules_revision:=0
var rules_root:DirAccess
var rule_files:Dictionary={}
var confirmed_actions:Array=[]
var action_feedback_dropped:=0

func reset_prediction()->void:
	prediction_state.clear()
	pending.clear()
	history.clear()
	correction=Vector3.ZERO
	actor_id=-1
	predicted_tick=-1
	confirmed_tick=-1
	next_step_time=-1.
	movement_ack=-1
	reliable_ack=-1
	aim_resolved=-1
	movement=Vector3.ZERO
	held_flags=0
	failed=false
	confirmed_actions.clear()
	action_feedback_dropped=0

func configure(map:Dictionary,preserve_inputs:bool=false)->bool:
	var next_predictor:=NautilusBridge.new()
	if next_predictor.motion_scene_start(float(map.radius),float(map.gravity),map.terrain,map.scenery,map.resources)!=0:return false
	if rules_root and next_predictor.motion_scene_load_rules(rules_root.get_current_dir(),rules_revision)!=0:return false
	var old_pending:=pending.duplicate(true)
	var old_actor:=actor_id
	var old_move_ack:=movement_ack
	var old_action_ack:=reliable_ack
	var old_aim_resolved:=aim_resolved
	var old_movement:=movement
	var old_flags:=held_flags
	predictor=next_predictor
	reset_prediction()
	# 同一场景的几何刷新不丢弃未确认输入；真正切换场景则使用全新基线。
	if preserve_inputs:
		pending.assign(old_pending)
		actor_id=old_actor
		movement_ack=old_move_ack
		reliable_ack=old_action_ack
		aim_resolved=old_aim_resolved
		movement=old_movement
		held_flags=old_flags
	return true

func load_rules(root:String,revision:int)->bool:
	if predictor==null or revision<=0:return false
	if predictor.motion_scene_load_rules(root,revision)!=0:return false
	rules_revision=revision
	# 规则版本边界不能用新规则重放旧版本输入。等待同版本权威基线。
	reset_prediction()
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

func record_world(tick:int,buildings:Array,actors:Array,resources:Array,actor_ticks:Dictionary)->void:
	history.record(tick,buildings,actors,resources,actor_ticks)

func record_remote_motion(row:Array,tick:int)->void:
	history.record_remote(row,tick)

func apply_world(tick:int)->bool:
	var world:Dictionary=history.sample(tick)
	if world.is_empty() or predictor.motion_scene_update(world.buildings,world.actors,world.resources)!=0:
		failed=true
		push_error("Nautilus 历史世界样本不可用")
		return false
	return true

func read_state(value:Dictionary)->bool:
	if value.is_empty():
		failed=true
		push_error("Nautilus 共享角色模拟失败")
		return false
	prediction_state=value
	foot=value.foot
	facing=value.f
	return true

func apply_event(event:Dictionary)->bool:
	var result:int
	if event.kind=="aim":
		result=predictor.motion_scene_actor_aim(event.camera,event.direction)
		# 纠偏后相机可能超出允许范围；本次瞄准拒绝不应使整个预测器失效。
		if result==1:return true
	else:
		var command:int=int(event.command) if event.discrete else 0
		var item:int=int(event.item) if event.discrete else 0
		if not event.continuous and command==0 and item==0:return true
		result=predictor.motion_scene_actor_input(event.move,event.face,int(event.flags),command,int(event.target),item,bool(event.continuous))
	if result in [0,5,7,13]:
		# 13 为待权威确认，7 为已知拒绝；原始事件保留到相应 ACK，不伪造动作。
		return true
	failed=true
	push_error("Nautilus 共享角色输入失败: %d"%result)
	return false

func step_once()->bool:
	if failed or predictor==null or prediction_state.is_empty():return false
	if not apply_world(predicted_tick):return false
	var tick:=predicted_tick+1
	for event in pending:
		if int(event.tick)==tick and not apply_event(event):return false
	if not read_state(predictor.motion_scene_actor_step()):return false
	predicted_tick=tick
	return true

func advance_to(now:float)->void:
	if confirmed_tick<0 or failed:return
	var old_tick:=predicted_tick
	while next_step_time<=now+0.00000001 and predicted_tick<confirmed_tick+MAX_AHEAD_TICKS:
		if not step_once():return
		next_step_time+=step_s
	if predicted_tick>=confirmed_tick+MAX_AHEAD_TICKS and next_step_time<=now:next_step_time=now+step_s
	var elapsed:=maxi(0,predicted_tick-old_tick)*step_s
	var smooth:=correction*exp(-22.0*elapsed)
	correction=correction.move_toward(smooth,6.0*elapsed)

func enqueue(event:Dictionary)->void:
	if pending.size()>=MAX_PENDING:
		failed=true
		push_error("Nautilus 预测输入队列超限")
		return
	pending.append(event)

func aim(seq:int,camera:Vector3,direction:Vector3,now:float)->void:
	advance_to(now)
	if confirmed_tick<0 or failed:return
	enqueue({"kind":"aim","expires":now+MAX_AHEAD_TICKS*step_s,"seq":seq,"tick":predicted_tick+1,"camera":camera,"direction":direction})

func input(seq:int,move:Vector3,face:Vector3,flags:int,now:float,command:int=0,target:int=0,item:int=0)->void:
	advance_to(now)
	if item==0:
		held_flags=flags
		movement=move
	if confirmed_tick<0 or failed:return
	enqueue({"kind":"motion","seq":seq,"tick":predicted_tick+1,"move":move,"face":face,"flags":flags,
		"command":command,"target":target,"item":item,"continuous":item==0,"discrete":command!=0 or item!=0})

func confirm(id:int,origin:Vector3,ack:int,action_ack:int,aim_sequence:int,tick:int,now:float,snapshot:String,revision:int)->bool:
	if revision!=rules_revision:return false
	if id==actor_id and tick<=confirmed_tick:return true
	advance_to(now)
	var old:=foot+correction
	var old_tick:=predicted_tick
	var changed_actor:=actor_id!=id
	var hard_reset:=changed_actor or prediction_state.is_empty() or origin.distance_to(foot)>3.
	if changed_actor:
		pending.clear()
		movement_ack=-1
		reliable_ack=-1
		aim_resolved=-1
	movement_ack=maxi(movement_ack,ack)
	reliable_ack=maxi(reliable_ack,action_ack)
	aim_resolved=maxi(aim_resolved,aim_sequence)
	# 权威基线已包含确认的输入；迟到的未确认输入最早在下一 tick 执行。
	for i in range(pending.size()-1,-1,-1):
		var event:Dictionary=pending[i]
		if event.kind=="aim":
			# 最后一条无序瞄准包也可能丢失，超出预测窗口后以权威快照为准。
			if int(event.seq)<=aim_resolved or now>=float(event.expires):
				pending.remove_at(i)
				continue
		else:
			event.continuous=bool(event.continuous) and int(event.seq)>movement_ack
			event.discrete=bool(event.discrete) and int(event.seq)>reliable_ack
			if not event.continuous and not event.discrete:
				pending.remove_at(i)
				continue
		event.tick=maxi(int(event.tick),tick+1)
	failed=false
	if not apply_world(tick):return false
	if predictor.motion_scene_restore_actor(revision,snapshot)!=0:return false
	if not read_state(predictor.motion_scene_actor_frame()):return false
	if int(prediction_state.combat.id)!=id:return false
	actor_id=id
	confirmed_tick=tick
	predicted_tick=tick
	var replay_end:=tick if changed_actor else clampi(old_tick,tick,tick+MAX_AHEAD_TICKS)
	while predicted_tick<replay_end:
		if not step_once():return false
	if hard_reset or old_tick<tick or next_step_time<0:next_step_time=now+step_s
	history.prune(tick)
	correction=Vector3.ZERO if hard_reset else old-foot
	return not failed

# 只记录权威反馈供表现和诊断使用；状态纠偏仍以权威快照和未确认输入重放为准。
func record_confirmed_actions(rows:Array,dropped:int,tick:int)->bool:
	if dropped<0 or rows.size()>256:return false
	var next:Array=[]
	for row in rows:
		if not row is Array or row.size()!=7:return false
		if int(row[0])>tick or int(row[1])!=actor_id:return false
		next.append({"tick":int(row[0]),"actor":int(row[1]),"command":int(row[2]),"decision":int(row[3]),"phase":int(row[4]),"target":int(row[5]),"serial":int(row[6])})
	confirmed_actions=next
	action_feedback_dropped=dropped
	return true

func display(now:float)->Vector3:
	advance_to(now)
	return foot+correction
