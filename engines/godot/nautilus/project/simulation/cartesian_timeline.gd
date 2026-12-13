extends RefCounted

# 非地表只重放连续平移。位置与朝向为双精度，推进和合法性判断使用服务端同一个函数。
const MAX_AHEAD:=preload("motion_timeline.gd").MAX_AHEAD_TICKS
const MAX_PENDING:=preload("motion_timeline.gd").MAX_PENDING
var step_s:=NautilusBridge.motion_step_seconds()
var pose:=PackedFloat64Array()
var kind:=0
var speed_mps:=0.
var movement:=Vector3.ZERO
var pending:Array[Dictionary]=[]
var confirmed_tick:=-1
var predicted_tick:=-1
var revision:=-1
var ack:=-1
var next_step:=-1.
var offset:=Vector3.ZERO

func position()->Vector3:
	return Vector3(pose[0],pose[1],pose[2])

func step()->bool:
	var facing:=Vector3.ZERO
	for event in pending:
		if event.tick!=predicted_tick+1:continue
		movement=event.move
		if not movement.is_zero_approx():facing=movement
	var next:=NautilusBridge.cartesian_step(kind,speed_mps,movement,facing,pose)
	if next.is_empty():return false
	pose=next
	predicted_tick+=1
	return true

func advance(now:float)->bool:
	if confirmed_tick<0:return false
	while next_step<=now+1e-8 and predicted_tick<confirmed_tick+MAX_AHEAD:
		if not step():return false
		next_step+=step_s
		offset*=exp(-22.*step_s)
	if next_step<=now:next_step=now+step_s
	return true

func input(sequence:int,direction:Vector3,now:float)->bool:
	if not advance(now) or pending.size()>=MAX_PENDING:return false
	if sequence<=ack or (not pending.is_empty() and sequence<=int(pending.back().seq)):return false
	pending.append({"seq":sequence,"tick":predicted_tick+1,"move":direction})
	return true

func confirm(packet:Dictionary,local:Array,now:float)->bool:
	if not packet.has_all(["cartesian_movement","cartesian_speed_mps"]):return false
	var tick:=int(packet.tick)
	if tick<=confirmed_tick:return true
	if int(packet.ack)<ack or int(packet.rules_revision)<revision:return false
	var active:Array=packet.cartesian_movement
	var p:Array=local[1]
	var f:Array=local[2]
	if active.size()!=3 or p.size()!=3 or f.size()!=3:return false
	var reset:=revision!=int(packet.rules_revision)
	var before:=Vector3.ZERO
	if reset:
		pending.clear()
		next_step=now+step_s
	elif not advance(now):return false
	else:before=position()+offset
	var end:=tick if reset else maxi(tick,predicted_tick)
	if tick>predicted_tick:next_step=now+step_s
	kind=int(packet.scene_kind)
	speed_mps=float(packet.cartesian_speed_mps)
	revision=int(packet.rules_revision)
	ack=int(packet.ack)
	pose=PackedFloat64Array([p[0],p[1],p[2],f[0],f[1],f[2]])
	movement=Vector3(active[0],active[1],active[2])
	if not is_finite(speed_mps) or speed_mps<0 or not movement.is_finite():return false
	for v in pose:
		if not is_finite(v):return false
	confirmed_tick=tick
	predicted_tick=tick
	# 权威快照已含最后生效的移动方向，未确认的停止指令同样要重放。
	while not pending.is_empty() and pending.front().seq<=ack:pending.pop_front()
	for event in pending:event.tick=maxi(event.tick,tick+1)
	while predicted_tick<end:
		if not step():return false
	offset=Vector3.ZERO if reset or before.distance_to(position())>3. else before-position()
	return true
