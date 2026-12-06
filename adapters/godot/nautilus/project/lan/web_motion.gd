extends RefCounted
# WebSocket 完成访客认证和 SDP/ICE 信令，DataChannel 只中继服务端允许的 UDP 指令。
var pc:WebRTCPeerConnection
var channel:WebRTCDataChannel
var udp:=PacketPeerUDP.new()
var signaling:WebSocketPeer

func signal_message(socket:WebSocketPeer,msg:Dictionary,port:int)->bool:
	if msg.has("offer"):
		if pc or not msg.offer is String:return false
		if not FileAccess.file_exists("res://addons/webrtc_native/webrtc_native.gdextension"):return true
		signaling=socket
		pc=WebRTCPeerConnection.new()
		var config:={}
		var stun:=OS.get_environment("NAUTILUS_STUN_URL")
		if stun.begins_with("stun:"):config.iceServers=[{"urls":[stun]}]
		if pc.initialize(config)!=OK:return false
		pc.session_description_created.connect(on_description)
		pc.ice_candidate_created.connect(func(mid,index,sdp):signaling.send_text(JSON.stringify({"ice":[mid,index,sdp]})))
		pc.data_channel_received.connect(func(ch):channel=ch)
		if udp.connect_to_host("127.0.0.1",port)!=OK:return false
		return pc.set_remote_description("offer",msg.offer)==OK
	if msg.has("ice"):
		if not pc:return true
		if not msg.ice is Array or msg.ice.size()!=3:return false
		return pc.add_ice_candidate(str(msg.ice[0]),int(msg.ice[1]),str(msg.ice[2]))==OK
	return false

func on_description(type:String,sdp:String)->void:
	if pc.set_local_description(type,sdp)==OK:signaling.send_text(JSON.stringify({"answer":sdp}))

func poll()->void:
	if not pc:return
	pc.poll()
	if not channel:return
	channel.poll()
	if channel.get_ready_state()!=WebRTCDataChannel.STATE_OPEN:return
	for i in mini(channel.get_available_packet_count(),64):
		var bytes:=channel.get_packet()
		if bytes.size()<=320:udp.put_packet(bytes)
	for i in mini(udp.get_available_packet_count(),128):
		channel.put_packet(udp.get_packet())

func close()->void:
	if channel:channel.close()
	if pc:pc.close()
	udp.close()
