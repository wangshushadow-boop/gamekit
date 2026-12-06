extends SceneTree
# 同一渲染时钟驱动两个真实 TCP 会话和正式客户端的移动表现层。
var channels:=[preload("motion_channel.gd").new(),preload("motion_channel.gd").new()]
var datagrams:=[0,0]
var peers:Array=[]
var frames:Array=[]
var buffers:Array=[]
var codes:Array=[]
var joined:=[false,false]
var seq:=[0,0]
var latest:=[{},{}]
var started:=-1.0
var next_send:=0.0
var start_foot:=Vector3.ZERO
var onset:=-1.0
var peak_correction:=0.0
var previous_remote:=Vector3.ZERO
var stalled:=0.0
var max_stall:=0.0
var seen_remote:=false
var authority:=Vector3.ZERO
var wall_position:=0.0
var last_local_z:=0.0
var rollback:=0.0
var wall_frames:=0
var confirmed_seq:=0

func check_lateral_prediction()->bool:
	var track:=preload("motion_timeline.gd").new()
	var origin:=Vector3.UP*256.0
	track.confirm(1,origin,Vector3.RIGHT,0,1,0.)
	track.input(1,Vector3.RIGHT*6.,Vector3.RIGHT,0.)
	var first:Vector3=track.display(.016)
	# 在两帧之间从右冲刺切到左。没有新回包时，两段位移应按各自持续时间积分。
	track.input(2,Vector3.LEFT*6.,Vector3.LEFT,.025)
	var turn:Vector3=track.display(.033)
	if absf(first.x-.096)>.001 or absf(turn.x-.102)>.001:return false
	# 同时刻连续收发快照和绘制不应改变显示位置，也不能接受迟到的旧 tick。
	track.confirm(1,origin,Vector3.LEFT,2,3,.033)
	track.confirm(1,origin+Vector3.RIGHT,Vector3.RIGHT,1,2,.033)
	if track.confirmed_tick!=3 or track.display(.033).distance_to(turn)>.001:return false
	# 丢包后只预测到上限，继续渲染不能凭空增加移动距离。
	return track.display(.4).distance_to(track.display(.5))<.001

func _initialize()->void:
	if not check_lateral_prediction():
		push_error("横向冲刺预测的换向、对账或断流时间不一致")
		quit(1)
		return
	Engine.max_fps=60
	codes=[OS.get_environment("LAN_GUEST"),OS.get_environment("LAN_OWNER")]
	for i in 2:
		var frame=load("res://lan/frame.gd").new()
		if not frame.start():
			quit(2)
			return
		frames.append(frame)
		buffers.append(PackedByteArray())
		var peer:=StreamPeerTCP.new()
		peers.append(peer)
		peer.connect_to_host("127.0.0.1",int(OS.get_environment("LAN_PORT")))

func _process(dt:float)->bool:
	var now:=Time.get_ticks_usec()*.000001
	for i in 2:
		var peer:StreamPeerTCP=peers[i]
		peer.poll()
		if peer.get_status()!=StreamPeerTCP.STATUS_CONNECTED:continue
		if not joined[i]:
			peer.set_no_delay(true)
			peer.put_data(("JOIN1 %s %013x\n"%[codes[i],i+10]).to_utf8_buffer())
			joined[i]=true
		var count:=peer.get_available_bytes()
		if count:
			buffers[i].append_array(peer.get_data(count)[1])
		var end:int=buffers[i].find(10)
		while end>=0:
			var packet:Dictionary=JSON.parse_string(buffers[i].slice(0,end).get_string_from_utf8())
			buffers[i]=buffers[i].slice(end+1)
			if packet.has("motion"):
				frames[i].apply_motion(packet.motion,int(packet.tick))
				if i==0:
					authority=frames[i].vec(packet.motion[3])
					confirmed_seq=int(packet.motion[5])
			else:
				var port:=OS.get_environment("MOTION_PORT_"+str(i))
				if packet.has("realtime") and not port.is_empty():channels[i].start("127.0.0.1",int(port),packet.realtime)
				channels[i].merge(packet)
				if not frames[i].apply(packet):
					quit(3)
					return false
				latest[i]=packet
				if i==0:
					for actor in packet.combat:
						if actor.id==packet["self"]:authority=frames[i].vec(actor.world_origin)
					confirmed_seq=int(packet.ack)
			end=buffers[i].find(10)
	for i in 2:channels[i].poll(frames[i],latest[i])
	if latest[0].get("players",[]).size()<2 or latest[1].get("players",[]).size()<2:return false
	if started<0:
		started=now
		start_foot=authority
		last_local_z=start_foot.z
	var age:=now-started
	if now>=next_send:
		next_send=now+.02
		for i in 2:
			var move:=Vector3.FORWARD if i==0 and age<3.5 else Vector3.ZERO
			seq[i]+=1
			var line:="I %d 0 0 %d 0 0 %d 0 0 0"%[seq[i],move.z,move.z]
			if channels[i].send_move(line):datagrams[i]+=1
			else:peers[i].put_data((line+"\n").to_utf8_buffer())
			frames[i].predict(seq[i],move,move,0)
	for i in 2:
		frames[i].interpolate(dt)
		channels[i].interpolate(frames[i],dt)
	var local:Vector3=frames[0].state.world_origin
	if onset<0 and local.distance_to(start_foot)>.01:onset=age
	rollback=maxf(rollback,local.z-last_local_z)
	last_local_z=local.z
	if absf(authority.z+8.02)<.15 and age<3.5:
		wall_frames+=1
		peak_correction=maxf(peak_correction,absf(local.z-authority.z))
		wall_position=authority.z
	for actor in frames[1].state.actors:
		if actor.id!=int(latest[0]["self"]):continue
		if age>.35 and age<1.4:
			var pos:Vector3=actor.p*frames[1].state.radius
			stalled=stalled+dt if pos.distance_to(previous_remote)<.002 else 0.0
			max_stall=maxf(max_stall,stalled)
			if previous_remote!=Vector3.ZERO and pos.distance_to(previous_remote)>.01:seen_remote=true
			previous_remote=pos
	if age>4.5:
		var residual:=local.distance_to(authority)
		print("按键到首次位移的帧间隔 %.1f ms，墙边显示偏差 %.3f m，远端最长停顿 %.1f ms，停止后偏差 %.3f m，最大单帧回拉 %.3f m，墙边 z %.2f"%[onset*1000,peak_correction,max_stall*1000,residual,rollback,wall_position])
		print("移动数据报发送数 ",datagrams,"，远端缓冲角色数 ",channels[1].tracks.size(),"，确认输入 ",confirmed_seq)
		if OS.has_environment("MOTION_PORT_0") and (datagrams.min()<100 or channels[1].tracks.is_empty()):
			quit(2)
			return false
		quit(0 if onset>=0 and onset<.05 and seen_remote and max_stall<.25 and peak_correction<.45 and residual<.05 and rollback<.35 and wall_frames>=10 and confirmed_seq>20 else 1)
	return false
