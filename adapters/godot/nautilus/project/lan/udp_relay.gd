extends RefCounted
# 宿主向局域网公布的 TCP/UDP 端口相同。在 Windows 上也通过回环进入 WSL 服务端。
var listener:=UDPServer.new()
var routes:Array=[]
func close()->void:
	for route in routes:
		route[0].close()
		route[1].close()
	routes.clear()
	listener.stop()

func poll(port:int,capacity:int)->void:
	listener.poll()
	var now:=Time.get_ticks_msec()
	if listener.is_connection_available():
		var client:=listener.take_connection()
		var upstream:=PacketPeerUDP.new()
		if routes.size()<capacity and upstream.connect_to_host("127.0.0.1",port)==OK:
			routes.append([client,upstream,now])
		else:client.close()
	for i in range(routes.size()-1,-1,-1):
		var route:Array=routes[i]
		for side in 2:
			var source:PacketPeerUDP=route[side]
			for n in mini(source.get_available_packet_count(),64):
				var packet:=source.get_packet()
				if packet.size()>1200:continue
				route[1-side].put_packet(packet)
				if side==1:route[2]=now
		if now-int(route[2])>3000:
			route[0].close()
			route[1].close()
			routes.remove_at(i)
