extends RefCounted
# 每条连接只替换握手前缀，角色编号和后续指令原样转发。
var guest:StreamPeerTCP
var host:StreamPeerTCP
var request:=PackedByteArray()
var response:=PackedByteArray()
var ticket:=PackedByteArray()
var upstream_ticket:=PackedByteArray()
var local_port:=0
var deadline:=0

func _init(public_code:String,seat_code:String,server_port:int)->void:
	ticket=("JOIN2 "+public_code+" ").to_utf8_buffer()
	upstream_ticket=("JOIN2 "+seat_code+" ").to_utf8_buffer()
	local_port=server_port

func accept(incoming:StreamPeerTCP)->void:
	guest=incoming
	guest.set_no_delay(true)
	deadline=Time.get_ticks_msec()+5000

func disconnect_guest()->void:
	if guest:guest.disconnect_from_host()
	if host:host.disconnect_from_host()
	guest=null
	host=null
	request.clear()
	response.clear()

func transfer(source:StreamPeerTCP,destination:StreamPeerTCP,buffer:PackedByteArray)->bool:
	if buffer.is_empty() and source.get_available_bytes()>0:
		var read:=source.get_partial_data(mini(source.get_available_bytes(),65536))
		if read[0]!=OK:return false
		buffer.append_array(read[1])
	if not buffer.is_empty():
		var sent:=destination.put_partial_data(buffer)
		if sent[0]!=OK:return false
		var rest:=buffer.slice(int(sent[1]))
		buffer.clear()
		buffer.append_array(rest)
	return true

func poll()->void:
	if not guest:return
	guest.poll()
	if guest.get_status()!=StreamPeerTCP.STATUS_CONNECTED:
		disconnect_guest()
		return
	if not host:
		var size:=mini(ticket.size()-request.size(),guest.get_available_bytes())
		if size>0:
			var read:=guest.get_partial_data(size)
			if read[0]!=OK:
				disconnect_guest()
				return
			request.append_array(read[1])
		if request!=ticket.slice(0,request.size()) or Time.get_ticks_msec()>deadline:
			disconnect_guest()
			return
		if request.size()<ticket.size():return
		request=upstream_ticket.duplicate()
		host=StreamPeerTCP.new()
		if host.connect_to_host("127.0.0.1",local_port)!=OK:
			disconnect_guest()
			return
	host.poll()
	if host.get_status()==StreamPeerTCP.STATUS_CONNECTING and Time.get_ticks_msec()<deadline:return
	if host.get_status()!=StreamPeerTCP.STATUS_CONNECTED:
		disconnect_guest()
		return
	if not transfer(guest,host,request) or not transfer(host,guest,response):
		disconnect_guest()
