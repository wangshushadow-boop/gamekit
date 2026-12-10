extends RefCounted
# 浏览器每帧发送一条命令；服务端仍使用原有的换行协议和访客权限。
var motion=preload("web_motion.gd").new()
var socket:=WebSocketPeer.new()
var upstream:=StreamPeerTCP.new()
var public_ticket:String
var guest_ticket:String
var port:int
var deadline:=Time.get_ticks_msec()+5000
var pending:=PackedByteArray()
var authenticated:=false

func _init(incoming:StreamPeerTCP,public_code:String,guest_code:String,game_port:int)->void:
	public_ticket=public_code
	guest_ticket=guest_code
	port=game_port
	socket.inbound_buffer_size=65536
	socket.outbound_buffer_size=262144
	socket.accept_stream(incoming)

func close()->void:
	motion.close()
	socket.close()
	upstream.disconnect_from_host()

func poll()->bool:
	socket.poll()
	var state:=socket.get_ready_state()
	if not authenticated and Time.get_ticks_msec()>deadline:return false
	if state!=WebSocketPeer.STATE_OPEN:return state==WebSocketPeer.STATE_CONNECTING
	if not authenticated:
		if not socket.get_available_packet_count():return true
		var fields:=socket.get_packet().get_string_from_ascii().split(" ")
		if fields.size()!=3 or fields[0]!="JOIN1" or fields[1]!=public_ticket:return false
		var login_key:=fields[2]
		if login_key.is_empty() or login_key.length()>128 or not login_key.is_valid_hex_number():return false
		if upstream.connect_to_host("127.0.0.1",port)!=OK:return false
		authenticated=true
		pending=("JOIN1 "+guest_ticket+" "+login_key+"\n").to_ascii_buffer()
	upstream.poll()
	if upstream.get_status()==StreamPeerTCP.STATUS_CONNECTING:return Time.get_ticks_msec()<deadline
	if upstream.get_status()!=StreamPeerTCP.STATUS_CONNECTED:return false
	while socket.get_available_packet_count():
		var command:=socket.get_packet()
		if command.size()>0 and command[0]==123:
			var msg=JSON.parse_string(command.get_string_from_utf8())
			if not msg is Dictionary:return false
			if not motion.signal_message(socket,msg,port):motion.close()
			continue
		if command.size()>512 or command.is_empty() or command.has(10) or command.has(13):return false
		pending.append_array(command)
		pending.append(10)
		if pending.size()>16384:return false
	motion.poll()
	if not pending.is_empty():
		var sent:=upstream.put_partial_data(pending)
		if sent[0]!=OK:return false
		pending=pending.slice(sent[1])
	if upstream.get_available_bytes() and socket.get_current_outbound_buffered_amount()<131072:
		var data:=upstream.get_partial_data(mini(65536,upstream.get_available_bytes()))
		if data[0]!=OK or socket.put_packet(data[1])!=OK:return false
	return true
