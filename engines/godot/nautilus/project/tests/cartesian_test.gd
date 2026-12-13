extends SceneTree

const Timeline=preload("res://simulation/cartesian_timeline.gd")

func check(kind:int)->bool:
	var track:=Timeline.new()
	var packet:={"scene_kind":kind,"tick":40,"ack":0,"rules_revision":1,
		"cartesian_speed_mps":5.,"cartesian_movement":[0.,0.,0.]}
	var local:=[42,[1.,2.,3.],[0.,0.,-1.]]
	if not track.confirm(packet,local,0.):return false
	var direction:=Vector3.UP if kind==1 else Vector3.RIGHT
	var start:=track.position()
	if not track.input(1,direction,0.) or not track.advance(.019):return false
	if track.position()!=start or not track.advance(.08):return false
	if not track.position().is_equal_approx(start+.4*direction):return false
	if not track.input(3,Vector3.ZERO,.08) or not track.advance(.12):return false
	# 权威晚一步才开始移动。已确认的方向在快照内，尚未确认的停止应在原定步生效。
	packet.tick=42
	packet.ack=1
	packet.cartesian_movement=[direction.x,direction.y,direction.z]
	var base:=start+.1*direction
	local=[42,[base.x,base.y,base.z],packet.cartesian_movement]
	if not track.confirm(packet,local,.12):return false
	if track.pending.size()!=1 or track.predicted_tick!=46 or not track.position().is_equal_approx(start+.3*direction):return false
	if not track.advance(.5) or track.predicted_tick!=42+Timeline.MAX_AHEAD:return false
	if not track.position().is_equal_approx(start+.3*direction):return false
	# 调速后从新权威位置重建，旧输入不再推演。
	packet.tick=48
	packet.ack=3
	packet.rules_revision=2
	packet.cartesian_speed_mps=10.
	if not track.confirm(packet,local,.5) or not track.pending.is_empty():return false
	if not track.advance(.52) or not track.position().is_equal_approx(base+.2*direction):return false
	if kind!=1 and not NautilusBridge.cartesian_step(kind,5.,Vector3.UP,Vector3.ZERO,track.pose).is_empty():return false
	# 大坐标转渲染向量之前仍保有亚米精度。
	var pose:=PackedFloat64Array([1e9,0.,0.,0.,0.,-1.])
	var next:=NautilusBridge.cartesian_step(kind,5.,Vector3.RIGHT,Vector3.ZERO,pose)
	if next.size()!=6 or absf(next[0]-1e9-.1)>=1e-6 or next[5]!=-1. or pose[0]!=1e9:return false
	pose[0]=1e12
	next=NautilusBridge.cartesian_step(kind,5.,Vector3.RIGHT,Vector3.RIGHT,pose)
	return next.size()==6 and next[0]==1e12 and next[3]==1.

func _initialize()->void:
	for kind in [1,2,3]:
		if not check(kind):
			push_error("局部空间 %d 移动、确认和重放不一致"%kind)
			quit(1)
			return
	print("Nautilus Cartesian replay OK")
	quit(0)
