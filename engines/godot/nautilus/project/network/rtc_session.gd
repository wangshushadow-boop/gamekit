extends RefCounted
# WebSocket 只负责认证与 SDP/ICE。建连后游戏消息按通道语义发送。
var ws:=WebSocketPeer.new()
var pc:WebRTCPeerConnection
var control:WebRTCDataChannel
var motion:WebRTCDataChannel
var codec:=NautilusWire.new()
var greeting:=PackedByteArray()
var opened:=false
var measure:=false
var rx_bytes:=0
var tx_bytes:=0
var _pending_frame:Dictionary={}

func connect_world(host:String,port:int,ticket:String,key:String)->Error:
	greeting=codec.login(ticket,key)
	var config:={}
	var stun:=OS.get_environment("NAUTILUS_STUN_URL")
	if not stun.is_empty():config.iceServers=[{"urls":[stun]}]
	pc=WebRTCPeerConnection.new()
	if pc.initialize(config)!=OK:return ERR_CANT_CREATE
	control=pc.create_data_channel("control",{"negotiated":true,"id":0})
	motion=pc.create_data_channel("motion",{"negotiated":true,"id":1,"ordered":false,"maxRetransmits":0})
	if not control or not motion:return ERR_CANT_CREATE
	pc.session_description_created.connect(send_offer)
	pc.ice_candidate_created.connect(send_candidate)
	return ws.connect_to_url("ws://%s:%d"%[host,port])

func send_offer(kind:String,sdp:String)->void:
	if pc.set_local_description(kind,sdp)==OK:ws.send_text("offer\n"+sdp)

func send_candidate(_mid:String,_index:int,sdp:String)->void:
	ws.send_text("ice\n"+sdp)

func close()->void:
	_pending_frame={}
	if control:control.close()
	if motion:motion.close()
	control=null
	motion=null
	if pc:pc.close()
	pc=null
	ws.close()
	opened=false

func poll()->bool:
	if not pc or not control or not motion:return false
	ws.poll()
	if ws.get_ready_state()>=WebSocketPeer.STATE_CLOSING:return false
	if ws.get_ready_state()==WebSocketPeer.STATE_OPEN and not greeting.is_empty():
		if ws.send(greeting)!=OK:return false
		greeting.clear()
	while ws.get_available_packet_count():
		var msg:=ws.get_packet().get_string_from_utf8()
		if msg=="ready":
			if pc.create_offer()!=OK:return false
		elif msg.begins_with("answer\n"):
			if pc.set_remote_description("answer",msg.substr(7))!=OK:return false
		else:return false
	pc.poll()
	if pc.get_connection_state() in [WebRTCPeerConnection.STATE_FAILED,WebRTCPeerConnection.STATE_CLOSED]:return false
	control.poll()
	motion.poll()
	var control_state:=control.get_ready_state()
	var motion_state:=motion.get_ready_state()
	if control_state>=WebRTCDataChannel.STATE_CLOSING or motion_state>=WebRTCDataChannel.STATE_CLOSING:return false
	opened=control_state==WebRTCDataChannel.STATE_OPEN and motion_state==WebRTCDataChannel.STATE_OPEN
	return true

func send(state:Dictionary,seq:int,kind:String,fields:Array,serial:int,fast:bool)->bool:
	return _write(motion if fast else control,codec.command(state,seq,kind,fields,serial))

func _write(channel:WebRTCDataChannel,packet:PackedByteArray)->bool:
	if not channel or channel.get_ready_state()!=WebRTCDataChannel.STATE_OPEN:return false
	if packet.is_empty() or channel.put_packet(packet)!=OK:return false
	if measure:tx_bytes+=packet.size()
	return true

func receive(channel:WebRTCDataChannel)->Dictionary:
	if not channel or (channel!=control and channel!=motion):return {"error":true}
	var bytes:=channel.get_packet()
	if channel.get_packet_error()!=OK:return {"error":true}
	if measure:rx_bytes+=bytes.size()
	return _accept(codec.decode(bytes),channel==motion)

func _accept(packet:Dictionary,fast:bool)->Dictionary:
	# 空字典表示可靠分片尚未收齐，快速通道只允许完整运动包。
	if packet.is_empty() and not fast:return packet
	if packet.has("error") or not packet.has("tick") or packet.has("motion")!=fast:return {"error":true}
	if not fast:
		if not _pending_frame.is_empty():return {"error":true}
		_pending_frame=packet
	return packet

func acknowledge(packet:Dictionary)->bool:
	# 连接只允许一个待确认帧。换场前后 tick 可能相同，必须确认原收包对象。
	if _pending_frame.is_empty() or not is_same(_pending_frame,packet):return false
	_pending_frame={}
	return _write(control,codec.acknowledge(packet.tick))
