extends RefCounted
# GDScript 仅管理网络时间、输入历史和表现纠偏；实际推进由独立 C++ Jolt 预测器完成。
var foot:=Vector3.ZERO
var facing:=Vector3.FORWARD
var correction:=Vector3.ZERO
var actor_id:=-1
var pending:Array=[]
var movement:=Vector3.ZERO
var look:=Vector3.ZERO
var radius:=256.0
var predictor:NautilusBridge
var prediction_state:Dictionary={}
var body_radius:=.32
var body_height:=1.8
var accumulator:=0.
var launch_seq:=-1
var reliable_ack:=-1
var failed:=false
var samples:Array=[]
var playback:=-1.0
var last_arrival:=-1.0
var jitter:=0.0
var sample_interval:=0.04
var last_confirmed:=-1.0
var predicted_time:=-1.0
var confirmed_tick:=-1
var profile:Dictionary={}

func configure(map:Dictionary)->bool:
	predictor=NautilusBridge.new()
	radius=float(map.radius)
	body_radius=float(map.player_radius)
	return predictor.motion_scene_start(radius,float(map.gravity),map.terrain,map.scenery,map.resources)==0

func update_scene(buildings:Array,actors:Array)->bool:
	return predictor!=null and predictor.motion_scene_update(buildings,actors)==0

func predicted_height()->float:
	return float(prediction_state.get("height",0.))

func input(seq:int,velocity:Vector3,direction:Vector3,now:float)->void:
	# 按键之前的时间仍属于旧速度，尤其是左右冲刺换向时。
	advance_to(now)
	pending.append([seq,velocity,direction,now,profile])
	if pending.size()>64:pending.pop_front()
	movement=velocity
	look=direction

func start_profile(cmd:Dictionary,now:float)->void:
	advance_to(now)
	profile=cmd
	input(cmd.seq,movement,look,now)

func end_profile()->void:
	profile={}
	for cmd in pending:cmd[4]={}

func confirm_action(ack:int,stance:int,height:float)->void:
	reliable_ack=maxi(reliable_ack,ack)
	if profile.is_empty() or ack<int(profile.seq):return
	if profile.has("distance"):
		if stance!=int(5 if profile.action==21 else 4):end_profile()
	else:
		# 起跳一经权威确认，竖直速度直接来自快照，不能重复施加初速度。
		end_profile()

func integrate(start:float,end:float)->void:
	if predictor==null or prediction_state.is_empty() or failed:return
	accumulator+=maxf(0.,end-start)
	while accumulator+0.00000001>=.02:
		var age:=maxf(0.,end-accumulator-float(profile.get("time",end)))
		var launch:=profile.has("speed") and int(profile.seq)>reliable_ack and int(profile.seq)!=launch_seq
		var result:Dictionary=predictor.motion_scene_step(prediction_state,movement,look,profile,age,launch,body_radius,body_height)
		if result.is_empty():
			failed=true
			push_error("Nautilus native motion prediction failed")
			return
		if launch:launch_seq=int(profile.seq)
		prediction_state=result
		foot=result.foot
		facing=result.f
		accumulator=maxf(0.,accumulator-.02)

func advance_to(now:float)->void:
	if last_confirmed<0:return
	var target:=minf(now,last_confirmed+.25)
	var elapsed:=target-predicted_time
	if elapsed<=0:return
	# 收包、输入和绘制共用单调时钟，每段时间只推进一次。
	integrate(predicted_time,target)
	predicted_time=target
	correction*=exp(-22.0*elapsed)

func confirm(id:int,origin:Vector3,forward:Vector3,ack:int,tick:int,now:float,height:float=0.,vertical_speed:float=0.,support_offset:float=0.,air_ready:bool=false)->void:
	if id==actor_id and tick<=confirmed_tick:return
	advance_to(now)
	var old:=foot+correction
	var reset:=actor_id!=id or origin.distance_to(foot)>3.0
	if reset:
		pending.clear()
		profile={}
		movement=Vector3.ZERO
		look=Vector3.ZERO
	while not pending.is_empty() and int(pending.front()[0])<=ack:pending.pop_front()
	actor_id=id
	confirmed_tick=tick
	foot=origin
	facing=forward
	prediction_state={"p":origin.normalized(),"f":forward,"height":height,"vertical_speed":vertical_speed,
		"support_offset":support_offset,"air_jump_ready":air_ready}
	accumulator=0.
	launch_seq=-1
	failed=false
	last_confirmed=now
	predicted_time=now
	for i in pending.size():
		var cmd:Array=pending[i]
		var end:float=pending[i+1][3] if i+1<pending.size() else now
		movement=cmd[1]
		look=cmd[2]
		profile=cmd[4]
		integrate(maxf(cmd[3],now-.25),end)
	correction=Vector3.ZERO if reset else (old-foot).limit_length(.45)

func display(now:float)->Vector3:
	advance_to(now)
	return foot+correction

# 播放时钟随服务器 tick 推进。突发到包时只改变播放速率，绝不倒放。
func push(tick:int,poses:Dictionary,now:float)->void:
	var t:=tick*.02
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
