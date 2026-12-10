extends RefCounted
# 探测成功才切换；收不到服务端回包时继续用可靠链路发送当前输入。
var peer:=PacketPeerUDP.new()
var cookie:=""
var seen:Dictionary={}
var tracks:Dictionary={}
var reliable_ticks:Dictionary={}
var last_reply:=-10000
var next_probe:=0

func start(host:String,port:int,key:String)->void:
	close()
	if key.length()==32 and peer.connect_to_host(host,port)==OK:cookie=key

func close()->void:
	peer.close()
	cookie=""
	seen.clear()
	tracks.clear()
	reliable_ticks.clear()
	last_reply=-10000
	next_probe=0

func poll(frame,latest:Dictionary)->void:
	if cookie.is_empty():return
	var now:=Time.get_ticks_msec()
	if now>=next_probe and now-last_reply>500:
		peer.put_packet((cookie+" ?").to_ascii_buffer())
		next_probe=now+250
	var changed_colliders:=false
	var local_motion:Dictionary={}
	while peer.get_available_packet_count():
		var msg=JSON.parse_string(peer.get_packet().get_string_from_utf8())
		if not msg is Dictionary:continue
		last_reply=now
		if not msg.has("motion") or latest.is_empty():continue
		var row:Array=msg.motion
		if row.size()!=8 or not row[7] is Array or row[7].size()!=20:continue
		var id:=int(row[0])
		var tick:=int(msg.tick)
		if id not in PackedInt64Array(latest.players) or tick<=int(reliable_ticks.get(id,-1)):continue
		if tick<=int(seen.get(id,{}).get("tick",-1)):continue
		seen[id]=msg
		if id==int(latest.self):local_motion=msg
		else:
			frame.apply_remote_motion(row,tick)
			changed_colliders=true
			record_pose(id,tick,row[1],row[2],row[3])
	if changed_colliders and not frame.update_colliders():push_error("Nautilus collision update failed")
	if not local_motion.is_empty():frame.apply_motion(local_motion.motion,int(local_motion.tick))

func send_move(line:String)->bool:
	return not cookie.is_empty() and Time.get_ticks_msec()-last_reply<500 and peer.put_packet((cookie+" "+line).to_ascii_buffer())==OK

func record_pose(id:int,tick:int,p:Array,f:Array,foot:Array)->void:
	if not tracks.has(id):tracks[id]=preload("motion_timeline.gd").new()
	var track=tracks[id]
	var pose:=[Vector3(p[0],p[1],p[2]),Vector3(f[0],f[1],f[2]),Vector3(foot[0],foot[1],foot[2])]
	track.push(tick,{id:pose},Time.get_ticks_usec()*.000001)

func merge(packet:Dictionary)->void:
	if cookie.is_empty():return
	var players:=PackedInt64Array(packet.players)
	for id in packet.left:reliable_ticks.erase(int(id))
	# 两条链路填入同一个远端播放时钟，切换时保留已缓冲的轨迹。
	var feet:={}
	for fighter in packet.combat:feet[int(fighter.id)]=fighter.world_origin
	for actor in packet.actors:
		var id:=int(actor[0])
		if id in players:reliable_ticks[id]=int(packet.tick)
		if id!=int(packet.self) and id in players and feet.has(id):
			record_pose(id,int(packet.tick),actor[1],actor[2],feet[id])
	for id in tracks.keys():
		if id not in players:tracks.erase(id)
	# TCP 世界快照可能晚于同一角色的 UDP 位置，保留较新的空间采样。
	for id in seen.keys():
		if id not in players:
			seen.erase(id)
			tracks.erase(id)
	for actor in packet.actors:
		var id:=int(actor[0])
		if not seen.has(id) or int(seen[id].tick)<=int(packet.tick):continue
		var row:Array=seen[id].motion
		actor[1]=row[1]
		actor[2]=row[2]
		actor[7]=row[3]
		for fighter in packet.combat:
			if int(fighter.id)==id:
				fighter.world_origin=row[3]
				fighter.height_m=row[4]
				break
		if id==int(packet.self):
			packet.ack=row[5]
			packet.local_motion_reliable_ack=row[6]
			packet.local_motion=row[7]
			packet.local_motion_tick=int(seen[id].tick)

func interpolate(frame,dt:float)->void:
	for actor in frame.state.actors:
		var id:=int(actor.id)
		if not tracks.has(id):continue
		var track=tracks[id]
		if frame.clock()-track.last_arrival>.25 or track.samples.size()<2:continue
		var alpha:float=track.render_time(dt)
		var a:Array=track.samples[0][1][id]
		var b:Array=track.samples[1][1][id]
		actor.p=a[0].lerp(b[0],alpha).normalized()
		actor.f=a[1].slerp(b[1],alpha).normalized()
		frame.state.combat_actors[id].world_origin=a[2].lerp(b[2],alpha)
