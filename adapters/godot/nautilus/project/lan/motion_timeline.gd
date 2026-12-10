extends RefCounted
# 只维护输入事件历史、权威恢复和显示纠偏。角色运动规则全部在共享 C++ 控制器。
var foot:=Vector3.ZERO
var facing:=Vector3.FORWARD
var correction:=Vector3.ZERO
var actor_id:=-1
var pending:Array[Dictionary]=[]
var movement:=Vector3.ZERO
var radius:=256.
var predictor:NautilusBridge
var prediction_state:Dictionary={}
var body_radius:=.32
var body_height:=1.8
var step_s:=NautilusBridge.motion_step_seconds()
var rules:Dictionary={"walk_speed":3.,"sprint_speed":6.,"crouch_speed":1.,"jump_s":.4,"jump_min":4.,"jump_max":6.}
var intent:Dictionary={"movement":Vector3.ZERO,"facing":Vector3.ZERO,"stance":0,"aiming":false,
	"charge_allowed":false,"blocked":false,"movement_scale":1.}
var failed:=false
var samples:Array=[]
var playback:=-1.0
var last_arrival:=-1.0
var jitter:=0.0
var sample_interval:=0.04
var last_confirmed:=-1.0
var predicted_time:=-1.0
var confirmed_tick:=-1
var movement_ack:=-1
var reliable_ack:=-1

func configure(map:Dictionary)->bool:
	predictor=NautilusBridge.new()
	radius=float(map.radius)
	body_radius=float(map.player_radius)
	return predictor.motion_scene_start(radius,float(map.gravity),map.terrain,map.scenery,map.resources)==0

func update_scene(buildings:Array,actors:Array)->bool:
	return predictor!=null and predictor.motion_scene_update(buildings,actors)==0

static func vec(v:Array)->Vector3:
	return Vector3(v[0],v[1],v[2])

func predicted_height()->float:
	return float(prediction_state.get("height",0.))

func is_airborne()->bool:
	return predicted_height()>0. or float(prediction_state.get("vertical_speed",0.))!=0.

func predicted_charge()->float:
	return clampf(float(prediction_state.get("jump_charge",0.))/float(rules.jump_s),0.,1.)

func dodge_phase()->float:
	if int(prediction_state.get("dodge_command",0))==0:return -1.
	return clampf(float(prediction_state.dodge_elapsed)/float(prediction_state.dodge_duration),0.,1.)

func update_rules(walk:float,sprint:float,crouch:float,action_config:Dictionary)->void:
	rules={"walk_speed":walk,"sprint_speed":sprint,"crouch_speed":crouch,
		"jump_s":float(action_config.jump_s),"jump_min":float(action_config.jump_min),"jump_max":float(action_config.jump_max)}

func remember(event:Dictionary)->bool:
	# 不能将尚未确认的离散动作作为普通移动静默丢弃；超限停止预测，等待权威恢复。
	if pending.size()>=256:
		failed=true
		return false
	pending.append(event)
	return true

func input(seq:int,move:Vector3,face:Vector3,now:float,stance:int=0,aiming:bool=false,charge_allowed:bool=false)->void:
	advance_to(now)
	var event:Dictionary={"seq":seq,"time":now,"input":{"movement":move,"facing":face,
		"stance":stance,"aiming":aiming,"charge_allowed":charge_allowed}}
	if remember(event):apply_event(event)

func queue_action(action:Dictionary,config:Dictionary,now:float)->void:
	advance_to(now)
	var event:Dictionary={"seq":int(action.seq),"time":now,"action":action.duplicate(true),"config":config.duplicate()}
	if remember(event):apply_event(event)

func set_admitted(seq:int,admitted:bool)->void:
	for event in pending:
		if event.has("action") and int(event.seq)==seq:event.action.admitted=admitted

func apply_event(event:Dictionary)->void:
	if event.has("input"):
		intent.merge(event.input,true)
		movement=intent.movement
	elif predictor!=null and not prediction_state.is_empty() and not failed:
		var result:Dictionary=predictor.motion_scene_action(prediction_state,event.action,event.config)
		if result.is_empty():failed=true
		else:prediction_state=result

func integrate_to(target:float)->void:
	if predictor==null or prediction_state.is_empty() or failed:return
	while predicted_time+step_s<=target+0.00000001:
		var request:Dictionary=rules.duplicate()
		request.merge(intent,true)
		var result:Dictionary=predictor.motion_scene_step(prediction_state,request,body_radius,body_height)
		if result.is_empty():
			failed=true
			push_error("Nautilus native motion prediction failed")
			return
		prediction_state=result
		foot=result.foot
		facing=result.f
		predicted_time+=step_s

func advance_to(now:float)->void:
	if last_confirmed<0:return
	var target:=minf(now,last_confirmed+.25)
	var old_time:=predicted_time
	integrate_to(target)
	correction*=exp(-22.0*maxf(0.,predicted_time-old_time))

# state 行顺序与 write_motion_state 一致；位置、动作时钟和两路 ACK 必须来自同一 tick。
func confirm(id:int,origin:Vector3,up:Vector3,forward:Vector3,ack:int,action_ack:int,tick:int,now:float,data:Array)->void:
	if data.size()!=20 or (id==actor_id and tick<=confirmed_tick):return
	advance_to(now)
	var old:=foot+correction
	var changed_actor:=actor_id!=id
	var hard_reset:=changed_actor or origin.distance_to(foot)>3.
	var phase:=0. if changed_actor or predicted_time<0. else fposmod(now-predicted_time,step_s)
	if changed_actor:
		pending.clear()
		movement_ack=-1
		reliable_ack=-1
	movement_ack=maxi(movement_ack,ack)
	reliable_ack=maxi(reliable_ack,action_ack)
	# 连续输入与可靠动作独立确认；移动 ACK 不得删除尚未执行的跳跃/闪避。
	for i in range(pending.size()-1,-1,-1):
		var event:Dictionary=pending[i]
		if int(event.seq)<=(reliable_ack if event.has("action") else movement_ack):pending.remove_at(i)
	actor_id=id
	confirmed_tick=tick
	foot=origin
	facing=forward
	prediction_state={"p":up,"f":forward,"height":float(data[0]),"vertical_speed":float(data[1]),
		"support_offset":float(data[2]),"air_jump_ready":bool(data[3]),"air_jump_press":bool(data[4]),
		"jump_charge":float(data[5]),"dodge_command":int(data[6]),"dodge_elapsed":float(data[7]),
		"dodge_duration":float(data[8]),"dodge_distance":float(data[9]),"dodge_direction":vec(data[10]),
		"dodge_serial":int(data[11]),"curve":PackedFloat64Array(data[12])}
	intent={"charge_allowed":bool(data[13]),"blocked":bool(data[14]),"movement_scale":float(data[15]),
		"stance":int(data[16]),"aiming":bool(data[17]),"movement":vec(data[18]),"facing":vec(data[19])}
	movement=intent.movement
	failed=false
	last_confirmed=now
	# 保留不足一固定步的时间相位；只重放尚未确认的输入，窗口仍为 250ms。
	var replay_start:=now if pending.is_empty() else maxf(now-.25,float(pending.front().time))
	var boundary:=now-phase
	predicted_time=boundary-ceilf(maxf(0.,boundary-replay_start)/step_s)*step_s
	for event in pending:
		integrate_to(maxf(replay_start,minf(now,float(event.time))))
		apply_event(event)
	integrate_to(now)
	correction=Vector3.ZERO if hard_reset else (old-foot).limit_length(.45)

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
