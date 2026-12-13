extends RefCounted

signal found(address:String,port:int,ticket:String)
signal failed(message:String)
signal notice(message:String)

enum { IDLE, SEARCH, STARTING, HOST }
const PORT:=28778
const DEV_PORT:=28780
const PREFIX:="NAUTILUS-RTC1"
const GAME_PORT:=28777
const SAVE_PATH="user://nautilus-online.sqlite3"
const HOST_SCRIPT="scripts/linux/run_nautilus_local.sh"
var development:=OS.get_environment("NAUTILUS_DEV")=="1" and "--dev" in OS.get_cmdline_user_args() and not "--client" in OS.get_cmdline_user_args()
var local_guest:="--dev-guest" in OS.get_cmdline_user_args()
var save_lock:=TCPServer.new()
var state:=IDLE
var probe:=PacketPeerUDP.new()
var responder:=PacketPeerUDP.new()
const LOCAL_HOST_FILE:="user://dedicated_owner.session"
var dedicated:=false
var nonce:=""
var next_probe:=0
var elect_at:=0
var deadline:=0
var process:Dictionary={}
var output:=""
var guest_ticket:=""
var owner_ticket:=""

func start(allow_host:bool=true)->void:
	close()
	if development and allow_host:
		# 单独的回环发现端口只回应本机调试副窗口，普通游玩不会误入。
		if responder.bind(DEV_PORT,"127.0.0.1")!=OK:
			failed.emit("本机调试发现端口 28780 已占用")
			return
		start_host()
		return
	if probe.bind(0,"127.0.0.1" if local_guest else "0.0.0.0")!=OK:
		failed.emit("无法打开局域网发现端口")
		return
	if not local_guest:probe.set_broadcast_enabled(true)
	# 同机的第二个窗口只查询第一位玩家；不同机器同时启动时用随机编号决定谁建世界。
	if allow_host and not local_guest:responder.bind(PORT,"0.0.0.0")
	nonce=Crypto.new().generate_random_bytes(8).hex_encode()
	var now:=Time.get_ticks_msec()
	next_probe=0
	elect_at=now+1600
	deadline=now+15000
	state=SEARCH

func start_server()->void:
	close()
	development=false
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
	if dedicated and was_host and FileAccess.file_exists(LOCAL_HOST_FILE):
		DirAccess.remove_absolute(ProjectSettings.globalize_path(LOCAL_HOST_FILE))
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
	output=""
	guest_ticket=""
	owner_ticket=""

func poll(ready:bool)->void:
	if state==IDLE:return
	if state==HOST and not OS.is_process_running(int(process.pid)):
		failed.emit("Jolt 服务端已退出")
		return
	while responder.is_bound() and responder.get_available_packet_count()>0:
		var fields:=responder.get_packet().get_string_from_utf8().split(" ",false)
		if fields.size()!=3 or fields[0]!=PREFIX or fields[1]!="FIND" or fields[2]==nonce:continue
		if state==SEARCH and nonce>fields[2]:continue
		var reply:="WAIT"
		if state==HOST and ready:
			reply="JOIN %d %s"%[GAME_PORT,guest_ticket]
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
				var ticket:=fields[4]
				# 专用宿主的本机管理凭证只交给回环地址，不通过发现报文发送。
				if not local_guest and FileAccess.file_exists(LOCAL_HOST_FILE):
					var local:=FileAccess.get_file_as_string(LOCAL_HOST_FILE).strip_edges().split(" ")
					if local.size()==2 and local[0]==ticket:
						address="127.0.0.1"
						port=GAME_PORT
						ticket=local[1]
				close()
				found.emit(address,port,ticket)
				return
	if now>=next_probe:
		var query:=("%s FIND %s"%[PREFIX,nonce]).to_utf8_buffer()
		var addresses:=["127.0.0.1"] if local_guest else ["255.255.255.255","127.0.0.1"]
		for ip in addresses:
			probe.set_dest_address(ip,DEV_PORT if local_guest else PORT)
			probe.put_packet(query)
		next_probe=now+250
	if now>=elect_at and responder.is_bound():
		start_host()
	elif now>=deadline:
		failed.emit("请先在主窗口登录调试世界" if local_guest else "未找到可连接的局域网世界")

func start_host()->void:
	var root:=OS.get_environment("GAMEKIT_PROJECT_ROOT")
	if root.is_empty():
		root=ProjectSettings.globalize_path("res://") if OS.has_feature("editor") else OS.get_executable_path().get_base_dir()
		root=root.trim_suffix("/")
		while not FileAccess.file_exists(root.path_join(HOST_SCRIPT)):
			var parent:=root.get_base_dir()
			if parent==root or parent.is_empty():break
			root=parent
	if not FileAccess.file_exists(root.path_join(HOST_SCRIPT)):
		failed.emit("未找到本机 Jolt 服务端启动脚本")
		return
	# 同一台机器只允许一个宿主写入本地世界。
	if not save_lock.is_listening() and save_lock.listen(28779,"127.0.0.1")!=OK:
		failed.emit("本机另一个世界正在使用这份存档")
		return
	var save:=ProjectSettings.globalize_path(SAVE_PATH)
	var data_root:String=load("res://data_paths.gd").data_root()
	var mode:="--dev" if development else "--play"
	if OS.get_name()=="Windows":
		process=OS.execute_with_pipe("wsl.exe",["--cd",root,"--exec","bash",HOST_SCRIPT,"windows",save,data_root,mode],false)
	else:
		process=OS.execute_with_pipe("bash",[root.path_join(HOST_SCRIPT),"linux",save,data_root,mode],false)
	if process.is_empty():
		failed.emit("无法启动本机 Jolt 服务端")
		return
	state=STARTING
	probe.close()
	notice.emit("正在启动本机调试世界…" if development else "正在创建局域网世界…")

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
		state=HOST
		output=""
		if development:
			# Windows 导出程序可能没有控制台。单独传递路径，不将登录凭证写入日志。
			var ready_path:=OS.get_environment("NAUTILUS_READY_FILE")
			var ready:=FileAccess.open(ready_path+".tmp",FileAccess.WRITE)
			if ready:
				ready.store_string(JSON.stringify([ProjectSettings.globalize_path(SAVE_PATH),load("res://data_paths.gd").data_root()]))
				ready.close()
				DirAccess.rename_absolute(ready_path+".tmp",ready_path)
		if dedicated:
			var local:=FileAccess.open(LOCAL_HOST_FILE,FileAccess.WRITE)
			if local:
				if OS.get_name()=="Windows" or FileAccess.set_unix_permissions(LOCAL_HOST_FILE,FileAccess.UNIX_READ_OWNER|FileAccess.UNIX_WRITE_OWNER)==OK:
					local.store_string(guest_ticket+" "+owner_ticket)
				local.close()
			notice.emit("局域网服务端已就绪。网页加入码："+guest_ticket)
		else:found.emit("127.0.0.1",GAME_PORT,owner_ticket)
	elif not OS.is_process_running(int(process.pid)):
		failed.emit("本机 Jolt 服务端启动失败，请检查构建目录和 28777 端口")
