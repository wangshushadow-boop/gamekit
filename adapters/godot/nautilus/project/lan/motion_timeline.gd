extends RefCounted
# 走路和动作位移共享球面投影、障碍约束、输入重放与服务端位置校正。
var foot:=Vector3.ZERO
var facing:=Vector3.FORWARD
var correction:=Vector3.ZERO
var actor_id:=-1
var pending:Array=[]
var movement:=Vector3.ZERO
var look:=Vector3.ZERO
var radius:=256.0
var obstacles:Array=[]
var samples:Array=[]
var playback:=-1.0
var last_arrival:=-1.0
var jitter:=0.0
var sample_interval:=0.04
var last_confirmed:=-1.0
var predicted_time:=-1.0
var confirmed_tick:=-1
var profile:Dictionary={}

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
	if profile.is_empty() or ack<int(profile.seq):return
	if profile.has("distance"):
		if stance!=int(5 if profile.action==21 else 4):end_profile()
	elif height<=.001:end_profile()

func travel(t:float)->float:
	if not profile.has("distance"):
		return maxf(0.,profile.speed*t-.5*profile.gravity*t*t)
	var phase:=clampf(t/float(profile.duration),0.,1.)
	if profile.action==21:return profile.distance*smoothstep(0.,1.,phase)
	var curve:Array=profile.curve
	var index:=phase*(curve.size()-1)
	return profile.distance*lerpf(curve[floori(index)],curve[ceili(index)],index-floorf(index))

func integrate(start:float,end:float)->void:
	if foot.is_zero_approx():return
	if movement.is_zero_approx() and profile.is_empty():
		var direction:=look.slide(foot.normalized())
		if not direction.is_zero_approx():facing=direction.normalized()
		return
	while end>start:
		var finish:=minf(start+.02,end)
		var up:=foot.normalized()
		var delta:=movement.slide(up)*(finish-start)
		var height:=foot.length()
		var dodging:=false
		if not profile.is_empty():
			var since:=maxf(0.,start-float(profile.time))
			var until:=maxf(0.,finish-float(profile.time))
			var distance:=travel(until)-travel(since)
			if profile.has("distance"):
				dodging=since<float(profile.duration)
				if dodging:delta=Vector3(profile.direction).slide(up).normalized()*distance
			else:height+=distance
		if not dodging and not look.slide(up).is_zero_approx():facing=look.slide(up).normalized()
		var next:Vector3=(foot+delta).normalized()
		for circle in obstacles:
			# 检查整段位移，快速翻滚也不能在两帧之间越过一个小障碍。
			var segment:=next-up
			var length_sq:=segment.length_squared()
			if length_sq==0.:break
			var center:Vector3=circle[0]
			var near:=up+segment*clampf((center-up).dot(segment)/length_sq,0.,1.)
			if near.distance_squared_to(center)<minf(circle[1],up.distance_squared_to(center)):
				next=up
				break
		foot=next*height
		start=finish

func advance_to(now:float)->void:
	if last_confirmed<0:return
	var target:=minf(now,last_confirmed+.25)
	var elapsed:=target-predicted_time
	if elapsed<=0:return
	# 收包、输入和绘制共用单调时钟，每段时间只推进一次。
	integrate(predicted_time,target)
	predicted_time=target
	correction*=exp(-22.0*elapsed)

func confirm(id:int,origin:Vector3,forward:Vector3,ack:int,tick:int,now:float)->void:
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
