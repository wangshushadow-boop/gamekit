extends RefCounted
# 本机预测按整数模拟 tick 重放。脚本只维护输入、已知世界历史、确认与显示纠偏。
const MAX_AHEAD_TICKS:=12
const MAX_PENDING:=256
const MAX_CORRECTION_SPEED_MPS:=8.0
const MAX_TRAILING_M:=0.25
var history=preload("world_history.gd").new()
var predictor:NautilusBridge
var prediction_state:Dictionary={}
var pending:Array[Dictionary]=[]
var foot:=Vector3.ZERO
var facing:=Vector3.FORWARD
var movement:=Vector3.ZERO
var held_flags:=0
var correction:=Vector3.ZERO
var correction_time:=-1.0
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
var confirmed_actions:Array=[]
var action_feedback_dropped:=0

func reset_prediction(preserve_inputs:bool=false)->void:
	prediction_state={}
	history.clear()
	foot=Vector3.ZERO
	facing=Vector3.FORWARD
	correction=Vector3.ZERO
	correction_time=-1.0
	failed=false
	confirmed_actions.clear()
	action_feedback_dropped=0
	# 同场景几何刷新保留输入和回放终点，等待用新碰撞重建预测。
	if preserve_inputs:return
	pending.clear()
	actor_id=-1
	confirmed_tick=-1
	predicted_tick=-1
	next_step_time=-1.
	movement_ack=-1
	reliable_ack=-1
	aim_resolved=-1
	movement=Vector3.ZERO
	held_flags=0

func configure(map:Dictionary,preserve_inputs:bool=false,root:String="",revision:int=0)->bool:
	if preserve_inputs and revision<rules_revision:return false
	var next_predictor:=NautilusBridge.new()
	if next_predictor.motion_scene_start(float(map.radius),map.terrain,map.scenery,map.resources)!=0:return false
	if revision>0 and next_predictor.motion_scene_load_rules(root,revision)!=0:return false
	predictor=next_predictor
	reset_prediction(preserve_inputs and rules_revision==revision)
	rules_revision=revision
	return true

func load_rules(root:String,revision:int)->bool:
	if predictor==null or revision<=rules_revision:return false
	if predictor.motion_scene_load_rules(root,revision)!=0:return false
	rules_revision=revision
	# 规则版本边界不能用新规则重放旧版本输入。等待同版本权威基线。
	reset_prediction()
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

func publish_state(value:Dictionary,tick:int)->void:
	prediction_state=value
	foot=value.foot
	facing=value.f
	predicted_tick=tick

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

func simulate(tick:int,events:Array[Dictionary])->Dictionary:
	# 第 N 步从 N-1 的世界开始，不能提前看到本步末尾的远端位置。
	if not apply_world(tick-1):return {}
	for event in events:
		if int(event.tick)==tick and not apply_event(event):return {}
	var value:=predictor.motion_scene_actor_step()
	if value.is_empty():
		failed=true
		push_error("Nautilus 共享角色模拟失败")
	return value

func advance_to(now:float)->void:
	if prediction_state.is_empty() or failed:return
	while next_step_time<=now+0.00000001 and predicted_tick<confirmed_tick+MAX_AHEAD_TICKS:
		var value:=simulate(predicted_tick+1,pending)
		if value.is_empty():return
		publish_state(value,predicted_tick+1)
		next_step_time+=step_s
	if predicted_tick>=confirmed_tick+MAX_AHEAD_TICKS and next_step_time<=now:next_step_time=now+step_s
	# 显示偏移独立于模拟步数，等确认时仍收敛。卡顿后限制单帧追赶，避免一次性回拉。
	var elapsed:=clampf(now-correction_time,0.0,0.03)
	correction_time=maxf(now,correction_time)
	var smooth:=correction*exp(-30.0*elapsed)
	correction=correction.move_toward(smooth,MAX_CORRECTION_SPEED_MPS*elapsed)

func enqueue(event:Dictionary)->void:
	if pending.size()>=MAX_PENDING:
		failed=true
		push_error("Nautilus 预测输入队列超限")
		return
	pending.append(event)

func aim(seq:int,camera:Vector3,direction:Vector3,now:float)->void:
	advance_to(now)
	if prediction_state.is_empty() or failed:return
	enqueue({"kind":"aim","expires":now+MAX_AHEAD_TICKS*step_s,"seq":seq,"tick":predicted_tick+1,"camera":camera,"direction":direction})

func input(seq:int,move:Vector3,face:Vector3,flags:int,now:float,command:int=0,target:int=0,item:int=0)->void:
	advance_to(now)
	if prediction_state.is_empty() or failed:return
	if item==0:
		held_flags=flags
		movement=move
	enqueue({"kind":"motion","seq":seq,"tick":predicted_tick+1,"move":move,"face":face,"flags":flags,
		"command":command,"target":target,"item":item,"continuous":item==0,"discrete":command!=0 or item!=0})

func remaining_inputs(ack:int,action_ack:int,aim_sequence:int,tick:int,now:float)->Array[Dictionary]:
	var remaining:Array[Dictionary]=[]
	for original in pending:
		var event:=original.duplicate()
		if event.kind=="aim":
			# 最后一条无序瞄准包也可能丢失，超出预测窗口后以权威快照为准。
			if int(event.seq)<=aim_sequence or now>=float(event.expires):continue
		else:
			# 一次按键可同时提交移动和动作；两部分由不同的确认序号裁剪。
			event.continuous=bool(event.continuous) and int(event.seq)>ack
			event.discrete=bool(event.discrete) and int(event.seq)>action_ack
			if not event.continuous and not event.discrete:continue
		event.tick=maxi(int(event.tick),tick+1)
		remaining.append(event)
	return remaining

# 延迟帧追上本地预测时，只限制沿行进方向的显示滞后。撞墙后的反向修正
# 仍按显示时间逐步回拉，不把侧向位移或回拉改成瞬移。
static func display_offset(offset:Vector3,direction:Vector3)->Vector3:
	var axis:=direction.normalized()
	return offset+axis*maxf(0.0,-offset.dot(axis)-MAX_TRAILING_M)

func confirm(id:int,origin:Vector3,ack:int,action_ack:int,aim_sequence:int,tick:int,now:float,snapshot:String,revision:int)->bool:
	if predictor==null or revision!=rules_revision or id<=0 or tick<0:return false
	if actor_id>=0 and actor_id!=id:return false
	if tick<=confirmed_tick:return not failed and not prediction_state.is_empty()
	if ack<movement_ack or action_ack<reliable_ack or aim_sequence<aim_resolved:return false
	# 原生场景将在恢复时被改写。校验或重放失败后冻结显示，禁止沿用半更新的模拟。
	failed=true
	if not apply_world(tick):return false
	if predictor.motion_scene_restore_actor(revision,snapshot)!=0:return false
	var value:=predictor.motion_scene_actor_frame()
	if value.is_empty() or int(value.combat.id)!=id:return false
	var remaining:=remaining_inputs(ack,action_ack,aim_sequence,tick,now)
	var replay_end:=predicted_tick
	var deadline:=next_step_time
	# 包到达时可能尚未绘制本帧。只补旧窗口内实际到期的步，长停顿不积欠模拟时间。
	if confirmed_tick>=0:
		while deadline<=now+0.00000001 and replay_end<confirmed_tick+MAX_AHEAD_TICKS:
			replay_end+=1
			deadline+=step_s
	if replay_end<tick or deadline<=now:deadline=now+step_s
	replay_end=clampi(replay_end,tick,tick+MAX_AHEAD_TICKS)
	for step in range(tick+1,replay_end+1):
		value=simulate(step,remaining)
		if value.is_empty():return false
	var old:=foot+correction
	var hard_reset:=prediction_state.is_empty() or origin.distance_to(foot)>3. or old.distance_to(value.foot)>3.
	publish_state(value,replay_end)
	pending=remaining
	movement_ack=ack
	reliable_ack=action_ack
	aim_resolved=aim_sequence
	actor_id=id
	confirmed_tick=tick
	next_step_time=deadline
	history.prune(tick)
	correction=Vector3.ZERO if hard_reset else display_offset(old-foot,movement)
	correction_time=now
	failed=false
	return true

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
