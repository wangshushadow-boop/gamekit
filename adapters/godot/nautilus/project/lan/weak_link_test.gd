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

func configure_test_track(track)->bool:
	var terrain:Array=[]
	terrain.resize(129*65)
	terrain.fill([0.,0])
	return track.configure({"radius":256.,"player_radius":.32,"gravity":10.,"terrain":terrain,"scenery":[],"resources":[]})

func motion_data(height:float=0.,vertical:float=0.,air_ready:bool=false)->Array:
	return [height,vertical,0.,air_ready,false,0.,0,0.,0.,0.,[0,0,0],0,[],false,false,1.,0,false,[0,0,0],[0,0,0]]

func check_lateral_prediction()->bool:
	var track:=preload("motion_timeline.gd").new()
	if not configure_test_track(track):return false
	var origin:=Vector3.UP*256.0
	track.confirm(1,origin,Vector3.UP,Vector3.RIGHT,0,0,1,0.,motion_data())
	track.rules.walk_speed=6.
	track.input(1,Vector3.RIGHT,Vector3.RIGHT,0.)
	var first:Vector3=track.display(.016)
	# 在两帧之间从右冲刺切到左。没有新回包时，两段位移应按各自持续时间积分。
	track.input(2,Vector3.LEFT,Vector3.LEFT,.025)
	var turn:Vector3=track.display(.033)
	# 未满 20ms 不推进；跨过第一步后旧输入产生 0.12m 位移。
	if absf(first.x)>.001 or absf(turn.x-.12)>.005:return false
	# 同时刻连续收发快照和绘制不应改变显示位置，也不能接受迟到的旧 tick。
	track.confirm(1,origin,Vector3.UP,Vector3.LEFT,2,2,3,.033,motion_data())
	track.confirm(1,origin+Vector3.RIGHT,Vector3.UP,Vector3.RIGHT,1,1,2,.033,motion_data())
	if track.confirmed_tick!=3 or track.display(.033).distance_to(turn)>.001:return false
	# 丢包后只预测到上限，继续渲染不能凭空增加移动距离。
	return track.display(.4).distance_to(track.display(.5))<.001

func _initialize()->void:
	if not check_lateral_prediction() or not check_action_motion() or not check_action_preview():
		push_error("移动和动作预测的时间、位移或确认不一致")
		quit(1)
		return
	if "--motion-only" in OS.get_cmdline_user_args():
		print("Nautilus native motion timeline smoke OK")
		quit(0)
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

func check_action_motion()->bool:
	var motion:=preload("motion_timeline.gd").new()
	if not configure_test_track(motion):return false
	var origin:=Vector3.UP*256.
	motion.confirm(1,origin,Vector3.UP,Vector3.RIGHT,0,0,1,0.,motion_data())
	var cmd:={"seq":1,"key":21,"admitted":true,"duration":.32,"distance":5.,"direction":Vector3.RIGHT,"curve":PackedFloat64Array()}
	motion.queue_action(cmd,motion.rules,0.)
	motion.input(2,Vector3.RIGHT,Vector3.RIGHT,.08)
	var half:=motion.display(.16)
	if absf(half.x-2.5)>.03:return false
	# UDP 连续输入先确认，可靠闪避仍未确认：动作必须保留且只执行一次。
	motion.confirm(1,origin,Vector3.UP,Vector3.RIGHT,2,0,2,.16,motion_data())
	if motion.pending.size()!=1 or absf(motion.dodge_phase()-.5)>.07:return false
	var accepted:=motion_data()
	accepted[6]=21
	accepted[7]=.16
	accepted[8]=.32
	accepted[9]=5.
	accepted[10]=[1,0,0]
	accepted[11]=9
	var p:Vector3=motion.prediction_state.p
	var f:Vector3=motion.prediction_state.f
	motion.confirm(1,motion.foot,p,f,2,1,3,.16,accepted)
	motion.display(.18)
	if not motion.pending.is_empty() or motion.dodge_phase()<=.5:return false
	# 蓄力按固定步累计；移动 ACK 超过松键序号也不能删除尚未确认的松键。
	var jump:=preload("motion_timeline.gd").new()
	if not configure_test_track(jump):return false
	jump.confirm(1,origin,Vector3.UP,Vector3.RIGHT,0,0,1,0.,motion_data())
	jump.queue_action({"seq":1,"key":28,"admitted":true},jump.rules,0.)
	jump.input(1,Vector3.ZERO,Vector3.RIGHT,0.,0,false,true)
	jump.display(.2)
	if absf(jump.predicted_charge()-.5)>.01:return false
	jump.queue_action({"seq":2,"key":4,"admitted":true},jump.rules,.2)
	jump.input(3,Vector3.ZERO,Vector3.RIGHT,.2)
	jump.display(.24)
	if not jump.is_airborne() or jump.prediction_state.vertical_speed<=0.:return false
	var charging:=motion_data()
	charging[5]=.2
	jump.confirm(1,origin,Vector3.UP,Vector3.RIGHT,3,1,2,.24,charging)
	if jump.pending.size()!=1 or not jump.is_airborne():return false
	var state:=motion_data(jump.predicted_height(),float(jump.prediction_state.vertical_speed),true)
	jump.confirm(1,jump.foot,jump.prediction_state.p,jump.facing,3,2,3,.24,state)
	var speed:float=jump.prediction_state.vertical_speed
	jump.display(.26)
	return jump.pending.is_empty() and jump.prediction_state.vertical_speed<speed and not jump.failed and not motion.failed

static func gate(command:int,clip:String="",duration:float=0.,required:int=3)->Array:
	return [command,clip,duration,3,required,0,1,0,0,0,0,0,[],command,0.,0.,0,0.,0.,.1,.48]

func check_action_preview()->bool:
	var frame:=preload("frame.gd").new()
	if not configure_test_track(frame.timeline):return false
	frame.timeline.confirm(1,Vector3.UP*256.,Vector3.UP,Vector3.RIGHT,0,0,1,0.,motion_data())
	var playback=frame.actions
	playback.config={"charge_s":1.,"jump_s":.4,"switch_s":.3,"jump_min":4.,"jump_max":6.,"gravity":10.,"prepare_s":.1,"heavy_s":.4}
	var attack:={"stage":0,"serial":0,"animation":"","pose_phase":-1.,"jump_charge_phase":0.,"attack_charge_phase":0.}
	var fighter:={"input_flags":0,"attack":attack,"stance":0,"height":0.,"dodge_phase":-1.,"quickbar":{"phase":-1.},
		"primary_binding":{"kind":1,"info":{"projectile":true}},"secondary_binding":{"kind":2},
		"guard_animation":"guard","switch_animation":"","world_origin":Vector3.UP*256.}
	frame.state=fighter.duplicate()
	frame.state.actors=[{"id":1,"hp":30,"p":Vector3.UP,"f":Vector3.RIGHT}]
	frame.state.combat_actors={1:fighter}
	var packet:={"action_gates":[gate(22,"draw",.3),gate(4),gate(28),gate(24)],"pose_gates":[gate(4)],
		"preview_airborne":false,"slots":[3,0,0,0],"switch_clips":[[3,"equip"]]}
	playback.update_permissions(packet,0.)
	playback.record(1,fighter,1,0.)
	playback.input(1,22,32,Vector3.ZERO,packet,frame.state,0.,frame.timeline)
	var draw:Dictionary=playback.draw(frame,.016,.016)
	if draw.attack.animation!="draw" or draw.attack.pose_phase<=0:return false
	# 服务端确认起手，并给出当前能释放的具体招式。
	playback.confirm(1)
	packet.action_gates=[gate(23,"release",.3),gate(24),gate(28)]
	playback.update_permissions(packet,0.)
	playback.input(2,23,0,Vector3.ZERO,packet,frame.state,.02,frame.timeline)
	if playback.draw(frame,.016,.036).attack.animation!="release":return false
	# 服务端保持待机即为拒绝；下一帧不能再播放预测攻击，也不能改写业务快照。
	playback.confirm(2)
	if playback.draw(frame,.016,.04).attack.stage!=0 or attack.stage!=0:return false
	playback.input(3,0,4,Vector3.ZERO,packet,frame.state,.05,frame.timeline)
	if playback.draw(frame,.016,.06).stance!=3:return false
	playback.input(4,24,0,Vector3.ZERO,packet,frame.state,.07,frame.timeline)
	var switching:Dictionary=playback.draw(frame,.016,.08).combat_actors[1]
	if switching.switch_animation!="equip" or switching.quickbar.phase<=0:return false
	playback.confirm(4)
	playback.input(5,28,8,Vector3.ZERO,packet,frame.state,.1,frame.timeline)
	frame.timeline.input(5,Vector3.ZERO,Vector3.ZERO,.1,0,false,true)
	if playback.draw(frame,.016,.12).attack.jump_charge_phase<=0 or fighter.stance!=0:return false
	frame.timeline.input(5,Vector3.ZERO,Vector3.ZERO,.12,0,false,false)
	playback.confirm(5)
	# 当前挥击未结束时连按，按下、释放和确认都不能把画面跳回起手。
	attack.merge({"stage":4,"serial":1,"animation":"slash_b","pose_phase":.7,"duration_s":.5},true)
	fighter.primary_binding.info.projectile=false
	packet.action_gates=[]
	playback.update_permissions(packet,0.)
	playback.record(1,fighter,7,.12)
	playback.input(6,22,32,Vector3.ZERO,packet,frame.state,.13,frame.timeline)
	var pressed:Dictionary=playback.draw(frame,.016,.14).attack
	playback.input(7,23,0,Vector3.ZERO,packet,frame.state,.15,frame.timeline)
	var released:Dictionary=playback.draw(frame,.016,.16).attack
	if pressed.animation!="slash_b" or pressed.pose_phase<=.7:return false
	if released.animation!="slash_b" or released.pose_phase<=pressed.pose_phase:return false
	# 即使相邻两击采用同一片段且快照落在同一阶段，新序号也要从自己的进度开始。
	attack.merge({"serial":2,"pose_phase":.55},true)
	playback.record(1,fighter,11,.20)
	playback.confirm(7)
	var next:Dictionary=playback.draw(frame,.016,.20).attack
	if next.serial!=2 or not is_equal_approx(next.pose_phase,.55):return false
	# 起跳的确认帧还没到，按下和释放攻击也应保持跳跃姿势。
	attack.merge({"stage":0,"animation":"","pose_phase":-1.},true)
	packet.action_gates=[gate(4),gate(22,"slash_a",.5)]
	playback.update_permissions(packet,0.)
	playback.record(1,fighter,12,.22)
	playback.input(8,4,0,Vector3.ZERO,packet,frame.state,.22,frame.timeline)
	playback.input(9,22,32,Vector3.ZERO,packet,frame.state,.23,frame.timeline)
	var rising:Dictionary=playback.draw(frame,.016,.245).combat_actors[1]
	if rising.height<=0 or rising.attack.stage!=0:return false
	playback.input(10,23,0,Vector3.ZERO,packet,frame.state,.25,frame.timeline)
	if playback.draw(frame,.016,.26).attack.stage!=0:return false
	playback.confirm(10)
	# 即使没有本机预测轨迹，服务端给出的离地高度也应阻止预播。
	fighter.height=.3
	frame.state.height=.3
	frame.timeline.confirm(1,Vector3.UP*256.3,Vector3.UP,Vector3.RIGHT,10,10,15,.28,motion_data(.3,0.,true))
	packet.action_gates=[gate(22,"slash_a",.5)]
	packet.preview_airborne=true
	playback.update_permissions(packet,.3)
	playback.record(1,fighter,15,.28)
	playback.input(11,22,32,Vector3.ZERO,packet,frame.state,.29,frame.timeline)
	if playback.draw(frame,.016,.30).attack.stage!=0:return false
	playback.input(12,23,0,Vector3.ZERO,packet,frame.state,.31,frame.timeline)
	fighter.height=0.
	frame.state.height=0.
	frame.timeline.confirm(1,Vector3.UP*256.,Vector3.UP,Vector3.RIGHT,12,12,17,.32,motion_data())
	packet.action_gates=[gate(22,"slash_a",.5)]
	packet.preview_airborne=false
	playback.update_permissions(packet,0.)
	playback.record(1,fighter,17,.32)
	if playback.draw(frame,.016,.32).attack.stage!=0:return false
	playback.input(13,22,32,Vector3.ZERO,packet,frame.state,.33,frame.timeline)
	if playback.draw(frame,.016,.34).attack.stage!=5:return false
	# 同一张地面快照：预测起跳后，空中专用攻击可在下一份快照前开始。
	playback.confirm(13)
	packet.preview_airborne=false
	packet.action_gates=[gate(4),gate(22,"air_slash",.4,5)]
	playback.update_permissions(packet,0.)
	playback.record(1,fighter,19,.36)
	playback.input(14,4,0,Vector3.ZERO,packet,frame.state,.36,frame.timeline)
	playback.input(15,22,32,Vector3.ZERO,packet,frame.state,.37,frame.timeline)
	return playback.draw(frame,.016,.38).attack.animation=="air_slash"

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
		frames[i].interpolate(dt,now)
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
