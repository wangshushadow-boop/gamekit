extends RefCounted
# 本地只预测地面平移与朝向，服务端负责重力、动作根运动和最终碰撞。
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

func input(seq:int,velocity:Vector3,direction:Vector3,now:float)->void:
	# 按键之前的时间仍属于旧速度，尤其是左右冲刺换向时。
	advance_to(now)
	pending.append([seq,velocity,direction,now])
	if pending.size()>64:pending.pop_front()
	movement=velocity
	look=direction

func advance_local(dt:float)->void:
	if foot.is_zero_approx():return
	var up:=foot.normalized()
	if not look.slide(up).is_zero_approx():facing=look.slide(up).normalized()
	if movement.is_zero_approx():return
	var next:Vector3=(foot+movement.slide(up)*dt).normalized()*foot.length()
	for circle in obstacles:
		var center:Vector3=circle[0]
		var d:=next.normalized().distance_squared_to(center)
		if d<circle[1] and d<up.distance_squared_to(center):return
	foot=next

func advance_to(now:float)->void:
	if last_confirmed<0:return
	var target:=minf(now,last_confirmed+.25)
	var elapsed:=target-predicted_time
	if elapsed<=0:return
	# 收包、输入和绘制共用单调时钟，每段时间只推进一次。
	while target>predicted_time:
		var step_end:=minf(predicted_time+.02,target)
		advance_local(step_end-predicted_time)
		predicted_time=step_end
	correction*=exp(-22.0*elapsed)

func confirm(id:int,origin:Vector3,forward:Vector3,ack:int,tick:int,now:float)->void:
	if id==actor_id and tick<=confirmed_tick:return
	advance_to(now)
	var old:=foot+correction
	var reset:=actor_id!=id or origin.distance_to(foot)>3.0
	if reset:
		pending.clear()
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
		advance_local(clampf(end-maxf(cmd[3],now-.25),0,.25))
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
