extends SceneTree

const Frame=preload("res://network/frame.gd")
const CURRENT={"universe_id":1,"instance_id":2,"player_id":7,"self":42,"scene_kind":0,
	"epoch":3,"tick":50,"rules_revision":9,"ack":30,"reliable_ack":22}

class TestSession extends "res://network/rtc_session.gd":
	var sent:Array[PackedByteArray]=[]
	func _write(_channel:WebRTCDataChannel,bytes:PackedByteArray)->bool:
		sent.append(bytes)
		return true

func check_frame_ack()->bool:
	var session:=TestSession.new()
	var motion:={"tick":50,"motion":[]}
	if not session._accept(motion,false).has("error") or not session._accept(CURRENT,true).has("error"):return false
	# 分片只在可靠通道组装，未组装完成和运动采样都不占用待确认位置。
	if not session._accept({},true).has("error") or not session._accept({},false).is_empty():return false
	if session._accept(motion,true)!=motion or session.acknowledge(motion):return false
	var frame:=session._accept(CURRENT.duplicate(),false)
	if not session.sent.is_empty() or session.acknowledge(frame.duplicate()):return false
	if not session._accept(CURRENT.duplicate(),false).has("error"):return false
	if not session.acknowledge(frame) or session.acknowledge(frame):return false
	if session.sent!=[session.codec.acknowledge(CURRENT.tick)]:return false
	# 旅行后即使步号相同，旧回调也不能确认新基线。
	var next:=CURRENT.duplicate()
	next.epoch+=1
	next.instance_id+=1
	session._accept(next,false)
	if session.acknowledge(frame) or not session.acknowledge(next):return false
	var rejected:=session._accept(CURRENT.duplicate(),false)
	session.close()
	if session.acknowledge(rejected) or session.sent.size()!=2:return false
	var disconnected:=preload("res://network/rtc_session.gd").new()
	if disconnected.poll() or not disconnected.receive(null).has("error"):return false
	var packet:=disconnected._accept(CURRENT.duplicate(),false)
	return not disconnected.acknowledge(packet)

func check(change:Dictionary,expected:Frame.Delivery)->bool:
	var packet:=CURRENT.duplicate()
	packet.tick=51
	packet.merge(change,true)
	if Frame.delivery(packet,CURRENT)==expected:return true
	push_error("快照接收次序错误 %s"%str(change))
	return false

func check_axes()->bool:
	var codec:=NautilusWire.new()
	var direction:=Vector3(1,0,-1).normalized()
	if codec.command(CURRENT,41,"I",[direction,direction,1,22,0],0).is_empty():return false
	if codec.command(CURRENT,42,"A",[Vector3(10,20,30),direction],0).is_empty():return false
	if not codec.command(CURRENT,43,"I",[Vector3.INF,direction,0,0,0],0).is_empty():return false
	return not codec.command(CURRENT,44,"X",[],0).is_empty()

func _initialize()->void:
	if Frame.delivery(CURRENT,{})!=Frame.Delivery.BASELINE or Frame.delivery({},CURRENT)!=Frame.Delivery.INVALID:
		quit(1)
		return
	# 旅行可进入模拟步更早的实例。旧代次不能反向触发旅行，也不允许跨实例复用确认。
	var ok:=check_axes() and check_frame_ack() and check({"epoch":4,"instance_id":1,"scene_kind":2,"tick":0,"ack":0},Frame.Delivery.BASELINE)
	ok=ok and check({"epoch":2,"tick":7000},Frame.Delivery.STALE)
	ok=ok and check({"tick":50},Frame.Delivery.STALE) and check({"tick":49},Frame.Delivery.STALE)
	for key in ["universe_id","instance_id","scene_kind","player_id","self","rules_revision","ack","reliable_ack"]:
		var change:={}
		change[key]=1 if key=="scene_kind" else int(CURRENT[key])-1
		ok=ok and check(change,Frame.Delivery.INVALID)
	ok=ok and check({"ack":41,"rules_revision":10},Frame.Delivery.UPDATE)
	ok=ok and check({"reliable_ack":39},Frame.Delivery.UPDATE)
	if ok:print("Nautilus frame ordering OK")
	quit(0 if ok else 1)
