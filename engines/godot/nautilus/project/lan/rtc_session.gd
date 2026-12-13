extends RefCounted
# WebSocket 只负责认证与 SDP/ICE。建连后游戏消息按通道语义发送。
var ws:=WebSocketPeer.new()
var pc:WebRTCPeerConnection
var control:WebRTCDataChannel
var motion:WebRTCDataChannel
var codec:=NautilusWire.new()
var greeting:=PackedByteArray()
var opened:=false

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
	if control:control.close()
	if motion:motion.close()
	control=null
	motion=null
	if pc:pc.close()
	pc=null
	ws.close()
	opened=false

func poll()->bool:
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
	if control:control.poll()
	if motion:motion.poll()
	if control and control.get_ready_state()==WebRTCDataChannel.STATE_OPEN:opened=true
	return not opened or control.get_ready_state()==WebRTCDataChannel.STATE_OPEN

func send(state:Dictionary,seq:int,kind:String,args:String,serial:int,fast:bool)->bool:
	var channel:=motion if fast else control
	if not channel or channel.get_ready_state()!=WebRTCDataChannel.STATE_OPEN:return false
	var fields:=Array(args.split(" ",false))
	var packet:=codec.command(state,seq,kind,fields,serial)
	if packet.is_empty():return false
	if packet.size()<=8192:return channel.put_packet(packet)==OK
	if fast or packet.size()>200000:return false
	for offset in range(0,packet.size(),8192):
		if channel.put_packet(codec.fragment(packet,offset))!=OK:return false
	return true

func receive(channel:WebRTCDataChannel)->Dictionary:
	var packet:Dictionary=codec.decode(channel.get_packet())
	if packet.has("tick") and not packet.has("motion"):
		if channel!=control or control.put_packet(codec.acknowledge(packet.tick))!=OK:return {"error":true}
	return packet
