extends SceneTree
const WorldFrame=preload("res://network/frame.gd")
# 同一渲染时钟驱动两个真实 WebRTC 会话和正式客户端的移动表现层。
var channels:=[preload("res://network/motion_channel.gd").new(),preload("res://network/motion_channel.gd").new()]
var datagrams:=[0,0]
var peers:Array=[]
var frames:Array=[]
var warming:=true
var acknowledged:=[false,false]
var codes:Array=[]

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
var authority_tick:=-1

func check_world_history()->bool:
	var history=preload("res://simulation/world_history.gd").new()
	var row:Array=[9,[0.,1.,0.],[0.,0.,-1.],0,0,100.,100.,[0.,10.,0.],.32,1.8,1]
	history.record(10,[],[row],[0],{9:10})
	row[1]=[1.,0.,0.]
	history.record(10,[],[row],[1],{9:10})
	history.record(9,[],[],[],{})
	history.record_remote([9,[0.,0.,1.],[1.,0.,0.],[0.,0.,10.],0.,0,0],12)
	history.record_remote([9,[1.,0.,0.],[0.,0.,1.],[10.,0.,0.],0.,0,0],11)
	if history.sample(11).actors[0][1]!=[0.,1.,0.]:return false
	if history.sample(12).actors[0][1]!=[0.,0.,1.]:return false
	# 低频角色未更新时保留上一条快速包，收到同 tick 可靠行后优先使用可靠位置。
	history.record(13,[],[row],[1],{9:10})
	history.prune(13)
	if not history.sample(12).is_empty() or history.sample(13).actors[0][1]!=[0.,0.,1.]:return false
	history.record_remote([9,[0.,1.,0.],[1.,0.,0.],[0.,10.,0.],0.,0,0],14)
	history.record(14,[],[row],[1],{9:14})
	if history.sample(14).actors[0][1]!=[1.,0.,0.]:return false
	history.record(15,[],[],[1],{})
	history.prune(15)
	return history.sample(15).actors.is_empty() and history.remote.is_empty()

func check_motion_channel()->bool:
	var frame=WorldFrame.new()
	var channel=preload("res://network/motion_channel.gd").new()
	frame.state={"actors":[{"id":1,"p":Vector3.UP}],"world_origin":Vector3.UP*10.,"combat_actors":{1:{"world_origin":Vector3.UP*10.}}}
	frame.timeline.movement=Vector3.RIGHT
	frame.actor_cache[2]=[]
	var packet:={"universe_id":1,"instance_id":2,"epoch":3,"self":1,"players":[1,2]}
	var msg:={"universe_id":1,"instance_id":2,"epoch":3,"tick":12,"motion":[1,[0.,1.,0.],[1.,0.,0.],[1.,10.,0.],0.,8,9]}
	channel.sample(msg,frame,packet)
	channel.interpolate(frame,.02)
	if frame.state.world_origin!=Vector3.UP*10. or not channel.tracks.is_empty():return false
	msg.motion[0]=2
	channel.sample(msg,frame,packet)
	channel.sample(msg,frame,packet)
	msg.tick=11
	channel.sample(msg,frame,packet)
	msg.tick=14
	msg.epoch=2
	channel.sample(msg,frame,packet)
	if channel.tracks[2].samples.size()!=1 or frame.timeline.history.remote[2].size()!=1:return false
	packet.players=[1]
	packet.actors=[]
	channel.merge(packet)
	return channel.tracks.is_empty() and channel.last_ticks.is_empty()

func check_native_prediction()->bool:
	var game:=NautilusBridge.new()
	var root_path:String=preload("res://data_paths.gd").data_root()
	if game.start(root_path,42,0,22,true)!=0:return false
	for item in game.inventory().items:
		if item.definition=="nautilus_sword":
			if int(item.slot)!=0 and game.equip_item(int(item.id),0)!=0:return false
			break
	var authority_state:Dictionary=game.snapshot()
	var id:=int(authority_state.actors[0].id)
	var origin:Vector3=authority_state.combat_actors[id].world_origin
	var snapshot:String=game.capture_actor_simulation()
	if snapshot.is_empty():return false
	var terrain:Array=[]
	terrain.resize(129*65)
	terrain.fill([0.,0])
	var track=preload("res://simulation/motion_timeline.gd").new()
	var map:={"radius":authority_state.radius,"terrain":terrain,"scenery":[],"resources":[]}
	if not track.configure(map):return false
	if not track.load_rules(root_path,1):return false
	track.record_world(1,[],[],[],{})
	if not track.confirm(id,origin,0,0,0,1,0.,snapshot,1):return false
	# 真实动作状态机收到连续移动，20ms 固定步之前不提前积分。
	var first:Vector3=track.display(0.)
	track.input(1,Vector3.RIGHT,Vector3.RIGHT,0,0.)
	if track.display(.016).distance_to(first)>.001:return false
	if track.display(.04).distance_to(first)<.03:return false
	# 重新初始化权威时钟，验证移动 ACK 不会提前删除未确认可靠闪避。
	if not track.confirm(id,origin,1,1,0,3,.05,snapshot,1):return false
	if not track.pending.is_empty():return false
	track.input(2,Vector3.RIGHT,Vector3.FORWARD,0,.05,21)
	track.input(3,Vector3.ZERO,Vector3.ZERO,0,.08)
	track.display(.15)
	if int(track.prediction_state.dodge_command)!=21:return false
	if not track.confirm(id,origin,3,1,0,5,.15,snapshot,1):return false
	if track.pending.size()!=1 or not track.pending[0].discrete or track.pending[0].continuous:return false
	if int(track.prediction_state.dodge_command)!=21:return false
	# 同一 actor snapshot 恢复真实动作组，非 GDScript 伪造候选表。
	if not track.confirm(id,origin,3,3,0,8,.16,snapshot,1):return false
	track.input(4,Vector3.ZERO,Vector3.ZERO,0,.16,22,-1)
	track.display(.22)
	if int(track.prediction_state.combat.stage)==0:return false
	track.input(5,Vector3.ZERO,Vector3.ZERO,0,.22,23)
	track.display(.34)
	var combat:Dictionary=track.prediction_state.combat
	if int(combat.stage)==0 or int(combat.combo_step)!=1 or bool(combat.buffered) or bool(combat.heavy):return false
	# 模拟最后一个瞄准包丢失。过期只终止预测，不提高确认序号。
	track.aim(6,origin,Vector3.FORWARD,.34)
	if not track.confirm(id,origin,5,5,0,18,.68,snapshot,1):return false
	if not track.pending.is_empty() or track.aim_resolved!=0:return false
	# 恢复的体力和动作绝不写回 catalog/权威 Game。
	if game.capture_actor_simulation()!=snapshot or not game.read_impacts().is_empty():return false
	return check_delayed_replay(game,track,map,root_path,id,origin,snapshot)

func check_delayed_replay(game:NautilusBridge,track,map:Dictionary,root_path:String,id:int,origin:Vector3,snapshot:String)->bool:
	track.input(7,Vector3.RIGHT,Vector3.RIGHT,1,.68)
	if not track.load_rules(root_path,2):return false
	if not track.pending.is_empty() or not track.prediction_state.is_empty() or track.held_flags!=0:return false
	track.record_world(0,[],[],[],{})
	if track.confirm(id,origin,0,0,0,0,0.,snapshot,1):return false
	if not track.confirm(id,origin,0,0,0,0,0.,snapshot,2):return false
	track.input(1,Vector3.RIGHT,Vector3.RIGHT,0,0.,21)
	track.aim(2,origin,Vector3.FORWARD,0.)
	track.input(3,Vector3.LEFT,Vector3.LEFT,0,.08)
	# 服务端走两步后才收到纠偏，客户端时钟已到第六步。动作已确认，移动与瞄准仍待确认。
	if game.submit_motion(Vector3.FORWARD,Vector3.FORWARD,0,0,0)!=0 or game.advance(40)!=2:return false
	var corrected:=game.capture_actor_simulation()
	var position:Vector3=game.snapshot().combat_actors[id].world_origin
	track.record_world(2,[],[],[],{})
	if not track.confirm(id,position,0,1,0,2,.12,corrected,2):return false
	if track.predicted_tick!=6 or track.pending.size()!=3:return false
	if track.pending[0].discrete or not track.pending[0].continuous or track.pending[0].tick!=3:return false
	if track.pending[1].kind!="aim" or track.pending[1].tick!=3 or track.pending[2].tick!=5:return false
	# 独立原生场景严格按第 3、5 步提交剩余输入，与纠偏重放的结果对照。
	var reference:=NautilusBridge.new()
	if reference.motion_scene_start(map.radius,map.terrain,[],[])!=0 or reference.motion_scene_load_rules(root_path,2)!=0:return false
	if reference.motion_scene_restore_actor(2,corrected)!=0:return false
	for direction in [Vector3.RIGHT,Vector3.LEFT]:
		if reference.motion_scene_actor_input(direction,direction,0,0,0,0,true)!=0:return false
		if direction==Vector3.RIGHT and reference.motion_scene_actor_aim(origin,Vector3.FORWARD)!=0:return false
		if reference.motion_scene_actor_step().is_empty() or reference.motion_scene_actor_step().is_empty():return false
	var expected:=reference.motion_scene_actor_frame()
	if not track.foot.is_equal_approx(expected.foot) or not track.facing.is_equal_approx(expected.f):return false
	if int(track.prediction_state.dodge_command)!=0:return false
	for stale_tick in [2,1]:
		if not track.confirm(id,origin,9,9,9,stale_tick,.15,snapshot,2):return false
	if track.pending.size()!=3 or track.predicted_tick!=6 or track.movement_ack!=0 or track.reliable_ack!=1:return false
	# 坏快照不得消费 ACK、修改预测行或推进时钟。
	if track.confirm(id,position,3,3,2,3,.15,"invalid",2):return false
	if not track.failed or track.pending.size()!=3 or track.movement_ack!=0 or track.aim_resolved!=0:return false
	if track.predicted_tick!=6 or not track.foot.is_equal_approx(expected.foot):return false
	if not track.confirm(id,position,1,1,2,3,.15,corrected,2):return false
	if track.pending.size()!=1 or track.pending[0].seq!=3 or track.predicted_tick!=7:return false
	# 地图刷新重建碰撞，既不丢弃输入，也不把回放终点退回基线。
	if not track.configure(map,true,root_path,2):return false
	track.record_world(4,[],[],[],{})
	if not track.confirm(id,position,1,1,2,4,.15,corrected,2):return false
	if track.predicted_tick!=7 or track.pending.size()!=1 or not track.correction.is_zero_approx():return false
	track.display(3.)
	if track.predicted_tick!=4+track.MAX_AHEAD_TICKS:return false
	if not track.confirm(id,position,3,1,2,6,3.,corrected,2):return false
	track.display(3.001)
	if track.predicted_tick!=4+track.MAX_AHEAD_TICKS or not track.pending.is_empty():return false
	return not track.failed

func _initialize()->void:
	if not check_world_history() or not check_motion_channel() or not check_native_prediction():
		push_error("共享 C++ 角色预测回归失败")
		quit(1)
		return
	if "--motion-only" in OS.get_cmdline_user_args():
		print("Nautilus native motion timeline smoke OK")
		quit(0)
		return
	Engine.max_fps=60
	codes=[OS.get_environment("LAN_GUEST"),OS.get_environment("LAN_OWNER")]
	for i in 2:
		var frame=WorldFrame.new()
		if not frame.start():
			quit(2)
			return
		frames.append(frame)
		var peer=preload("res://network/rtc_session.gd").new()
		peers.append(peer)
		if peer.connect_world("127.0.0.1",int(OS.get_environment("LAN_PORT")),codes[i],"%064x"%[i+10])!=OK:
			quit(2)
			return

func _process(dt:float)->bool:
	if peers.size()!=2:return false
	var now:=Time.get_ticks_usec()*.000001
	for i in 2:
		var peer=peers[i]
		if not peer.poll():
			printerr("WebRTC disconnected: ",i)
			quit(3)
			return false
		if not peer.opened:continue
		for channel in [peer.control,peer.motion]:
			while channel.get_available_packet_count():
				var packet:Dictionary=peer.receive(channel)
				if packet.is_empty():continue
				if packet.has("error"):
					push_error("Invalid FlatBuffer")
					quit(3)
					return false
				if packet.has("motion"):
					channels[i].sample(packet,frames[i],latest[i])
					if i==0 and packet.motion[0]==latest[i].get("self",-1) and int(packet.tick)>=authority_tick:
						authority_tick=int(packet.tick)
						authority=frames[i].vec(packet.motion[3])
						confirmed_seq=maxi(confirmed_seq,int(packet.motion[5]))
				else:
					var delivery:=WorldFrame.delivery(packet,latest[i])
					if delivery==WorldFrame.Delivery.STALE:
						if not peer.acknowledge(packet):
							quit(3)
							return false
						continue
					if delivery==WorldFrame.Delivery.INVALID or not frames[i].apply(packet):
						quit(3)
						return false
					channels[i].merge(packet)
					latest[i]=packet
					if int(packet.ack)>0:acknowledged[i]=true
					if i==0:
						for actor in packet.combat:
							if actor.id==packet["self"] and int(packet.tick)>=authority_tick:
								authority_tick=int(packet.tick)
								authority=frames[i].vec(actor.world_origin)
						confirmed_seq=maxi(confirmed_seq,int(packet.ack))
					if not peer.acknowledge(packet):
						quit(3)
						return false
	if latest[0].get("players",[]).size()<2 or latest[1].get("players",[]).size()<2:return false
	# 用出生在队列前面的角色测试撞墙，避免后面的角色先撞上队友。
	if warming:
		if not acknowledged[0] or not acknowledged[1]:
			for i in 2:
				seq[i]+=1
				peers[i].send(latest[i],seq[i],"I",[Vector3.ZERO,Vector3.FORWARD,0,0,0],0,false)
				frames[i].interpolate(dt,frames[i].clock())
			return false
		if frames[1].state.world_origin.z<frames[0].state.world_origin.z:
			frames.reverse()
			peers.reverse()
			channels.reverse()
			latest.reverse()
			seq.reverse()
		authority=frames[0].state.world_origin
		authority_tick=-1
		warming=false
		now=Time.get_ticks_usec()*.000001
	if started<0:
		started=now
		start_foot=frames[0].timeline.display(now)
		last_local_z=start_foot.z
	var age:=now-started
	if now>=next_send:
		next_send=now+.02-fmod(now-next_send,.02)
		for i in 2:
			var move:=Vector3.FORWARD if i==0 and age<3.5 else Vector3.ZERO
			seq[i]+=1
			var fast:=OS.get_environment("MOTION_CHANNEL")=="1"
			var args:=[move,move,0,0,0]
			if not peers[i].send(latest[i],seq[i],"I",args,0,fast):
				quit(2)
				return false
			if fast:datagrams[i]+=1
			frames[i].predict(seq[i],move,move,0)
	for i in 2:
		frames[i].interpolate(dt,now)
		channels[i].interpolate(frames[i],dt)
	var local:Vector3=frames[0].state.world_origin
	if onset<0 and local.distance_to(start_foot)>.01:onset=frames[0].clock()-started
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
		if OS.get_environment("MOTION_CHANNEL")=="1" and (datagrams.min()<100 or channels[1].tracks.is_empty()):
			quit(2)
			return false
		for connection in peers:connection.close()
		peers.clear()
		quit(0 if onset>=0 and onset<.05 and seen_remote and max_stall<.25 and peak_correction<.45 and residual<.05 and rollback<.35 and wall_frames>=10 and confirmed_seq>20 else 1)
	return false
