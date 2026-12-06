extends RefCounted

signal found(address:String,port:int,ticket:String)
signal failed(message:String)
signal notice(message:String)

enum { IDLE, SEARCH, STARTING, HOST }
const PORT:=28778
const PREFIX:="NAUTILUS1"
const GAME_PORT:=28777
const SaveData=preload("res://ui/tuning_data.gd")
var save_lock:=TCPServer.new()
var staged_data:DirAccess
var state:=IDLE
var probe:=PacketPeerUDP.new()
var responder:=PacketPeerUDP.new()
const Relay=preload("guest_listener.gd")
const WebGuest=preload("web_guest.gd")
const WEB_PORT:=28780
var web_listener:=TCPServer.new()
var browsers:Array[WebGuest]=[]
var motion_relay=preload("udp_relay.gd").new()
var listener:=TCPServer.new()
var relays:Array[Relay]=[]
var dedicated:=false
var nonce:=""
var next_probe:=0
var elect_at:=0
var deadline:=0
var process:Dictionary={}
var output:=""
var guest_ticket:=""
var public_ticket:=""
var owner_ticket:=""
var owner_relay:Relay

func start(allow_host:bool=true)->void:
	close()
	if probe.bind(0,"0.0.0.0")!=OK:
		failed.emit("无法打开局域网发现端口")
		return
	probe.set_broadcast_enabled(true)
	# 同机的第二个窗口只查询第一位玩家；不同机器同时启动时用随机编号决定谁建世界。
	if allow_host:responder.bind(PORT,"0.0.0.0")
	nonce=Crypto.new().generate_random_bytes(8).hex_encode()
	var now:=Time.get_ticks_msec()
	next_probe=0
	elect_at=now+1600
	deadline=now+15000
	state=SEARCH

func start_server()->void:
	close()
	dedicated=true
	if responder.bind(PORT,"0.0.0.0")!=OK:
		failed.emit("无法监听局域网发现端口 28778")
		return
	start_host()

func close()->void:
	var was_host:=state==HOST
	state=IDLE
	responder.close()
	probe.close()
	listener.stop()
	web_listener.stop()
	motion_relay.close()
	for browser in browsers:browser.close()
	browsers.clear()
	for relay in relays:relay.disconnect_guest()
	relays.clear()
	owner_relay=null
	dedicated=false
	if not process.is_empty():
		# 关闭匿名管道后，启动脚本回收它自己的 Jolt 子进程。
		process["stdio"].close()
		# 服务端收到 EOF 后写完最后一份快照，再释放宿主锁。
		if was_host:
			var until:=Time.get_ticks_msec()+5000
			while OS.is_process_running(int(process.pid)) and Time.get_ticks_msec()<until:
				OS.delay_msec(10)
		process["stderr"].close()
		process.clear()
	save_lock.stop()
	staged_data=null
	output=""
	guest_ticket=""

func poll(ready:bool)->void:
	if state==IDLE:return
	if state==HOST:
		motion_relay.poll(GAME_PORT,relays.size()+2)
		if dedicated and not OS.is_process_running(int(process.pid)):
			failed.emit("Jolt 服务端已退出")
			return
		for i in range(relays.size()-1,-1,-1):
			var relay:=relays[i]
			relay.poll()
			if not relay.guest:
				if relay==owner_relay:owner_relay=null
				relays.remove_at(i)
		for i in range(browsers.size()-1,-1,-1):
			if not browsers[i].poll():
				browsers[i].close()
				browsers.remove_at(i)
		if web_listener.is_connection_available():
			var stream:=web_listener.take_connection()
			if browsers.size()<32:browsers.append(WebGuest.new(stream,public_ticket,guest_ticket,GAME_PORT))
			else:stream.disconnect_from_host()
		if listener.is_connection_available():
			var incoming:=listener.take_connection()
			var local_owner:=dedicated and not owner_relay and incoming.get_connected_host() in IP.get_local_addresses()
			var relay:=Relay.new(public_ticket,owner_ticket if local_owner else guest_ticket,GAME_PORT)
			if local_owner:owner_relay=relay
			relay.accept(incoming)
			relays.append(relay)
	while responder.is_bound() and responder.get_available_packet_count()>0:
		var fields:=responder.get_packet().get_string_from_utf8().split(" ",false)
		if fields.size()!=3 or fields[0]!=PREFIX or fields[1]!="FIND" or fields[2]==nonce:continue
		if state==SEARCH and nonce>fields[2]:continue
		var reply:="WAIT"
		if state==HOST and ready:
			reply="JOIN %d %s"%[listener.get_local_port(),public_ticket]
		responder.set_dest_address(responder.get_packet_ip(),responder.get_packet_port())
		responder.put_packet(("%s %s %s"%[PREFIX,fields[2],reply]).to_utf8_buffer())
	if state==STARTING:
		read_startup()
	elif state==SEARCH:
		search()

func search()->void:
	var now:=Time.get_ticks_msec()
	while probe.get_available_packet_count()>0:
		var fields:=probe.get_packet().get_string_from_utf8().split(" ",false)
		if fields.size()<3 or fields[0]!=PREFIX or fields[1]!=nonce:continue
		match fields[2]:
			"WAIT":
				elect_at=now+2000
				deadline=now+15000
			"JOIN":
				if fields.size()!=5 or not fields[3].is_valid_int():continue
				var port:=int(fields[3])
				if port<1 or port>65535:continue
				if fields[4].length()!=32 or not fields[4].is_valid_hex_number():continue
				var address:=probe.get_packet_ip()
				close()
				found.emit(address,port,fields[4])
				return
	if now>=next_probe:
		var query:=("%s FIND %s"%[PREFIX,nonce]).to_utf8_buffer()
		for ip in ["255.255.255.255","127.0.0.1"]:
			probe.set_dest_address(ip,PORT)
			probe.put_packet(query)
		next_probe=now+250
	if now>=elect_at and responder.is_bound():
		start_host()
	elif now>=deadline:
		failed.emit("未找到可连接的局域网世界")

func start_host()->void:
	var root:=OS.get_environment("GAMEKIT_PROJECT_ROOT")
	if root.is_empty():
		root=ProjectSettings.globalize_path("res://") if OS.has_feature("editor") else OS.get_executable_path().get_base_dir()
		root=root.trim_suffix("/")
		while not FileAccess.file_exists(root.path_join("scripts/run_nautilus_local.sh")):
			var parent:=root.get_base_dir()
			if parent==root or parent.is_empty():break
			root=parent
	if not FileAccess.file_exists(root.path_join("scripts/run_nautilus_local.sh")):
		failed.emit("未找到本机 Jolt 服务端启动脚本")
		return
	if not SaveData.hold_save(save_lock):
		failed.emit("本机另一个世界正在使用这份存档")
		return
	var save:=ProjectSettings.globalize_path(SaveData.SAVE_PATH)
	var data_root:String=load("res://data_paths.gd").data_root()
	var rules:=""
	if FileAccess.file_exists(save):
		var config:Variant=SaveData.decode(FileAccess.get_file_as_bytes(save))
		if not config is Dictionary:
			failed.emit("无法读取世界的配置存档")
			return
		if not config.is_empty():
			staged_data=SaveData.stage(data_root,config.base)
			if not staged_data:
				failed.emit("无法准备存档的游戏配置")
				return
			data_root=staged_data.get_current_dir()
			if config.creation.has("world.yaml"):
				rules=data_root.path_join("active-world.yaml")
				var file:=FileAccess.open(rules,FileAccess.WRITE)
				if not file or not file.store_string(config.creation["world.yaml"]):
					failed.emit("无法准备当前星球的运行参数")
					return
				file.close()
	if OS.get_name()=="Windows":
		process=OS.execute_with_pipe("wsl.exe",["--cd",root,"--exec","bash","scripts/run_nautilus_local.sh","windows",save,data_root,rules],false)
	else:
		process=OS.execute_with_pipe("bash",[root.path_join("scripts/run_nautilus_local.sh"),"linux",save,data_root,rules],false)
	if process.is_empty():
		failed.emit("无法启动本机 Jolt 服务端")
		return
	state=STARTING
	probe.close()
	notice.emit("正在创建局域网世界…")

func read_startup()->void:
	var errors:FileAccess=process["stderr"]
	var stream:FileAccess=process["stdio"]
	if errors.get_length()>0:
		print(errors.get_buffer(mini(65536,errors.get_length())).get_string_from_utf8().strip_edges())
	if stream.get_length()>0:
		output+=stream.get_buffer(mini(256,stream.get_length())).get_string_from_ascii()
	if output.count("\n")>=2:
		var lines:=output.strip_edges().replace("\r","").split("\n")
		owner_ticket=lines[0].trim_prefix("OWNER ")
		guest_ticket=lines[1].trim_prefix("GUEST ")
		if owner_ticket.length()!=32 or guest_ticket.length()!=32 or not owner_ticket.is_valid_hex_number() or not guest_ticket.is_valid_hex_number():
			failed.emit("本机服务端启动信息无效")
			return
		if listener.listen(0,"0.0.0.0")!=OK:
			failed.emit("无法监听局域网玩家连接")
			return
		if motion_relay.listener.listen(listener.get_local_port(),"0.0.0.0")!=OK:
			failed.emit("无法监听移动转发端口")
			return
		if web_listener.listen(WEB_PORT,"0.0.0.0")!=OK:
			failed.emit("无法监听网页连接端口 28780")
			return
		state=HOST
		output=""
		public_ticket=Crypto.new().generate_random_bytes(16).hex_encode()
		if dedicated:notice.emit("局域网服务端已就绪。网页加入码："+public_ticket)
		else:found.emit("127.0.0.1",GAME_PORT,owner_ticket)
	elif not OS.is_process_running(int(process.pid)):
		failed.emit("本机 Jolt 服务端启动失败，请检查构建目录和 28777 端口")
