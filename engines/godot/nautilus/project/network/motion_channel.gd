extends RefCounted
var tracks:Dictionary={}
var last_ticks:Dictionary={}
func close()->void:
	clear_tracks()

func clear_tracks()->void:
	tracks.clear()
	last_ticks.clear()

func sample(msg:Dictionary,frame,latest:Dictionary)->void:
	if latest.is_empty() or not msg.has_all(["motion","tick","universe_id","instance_id","epoch"]):return
	if msg.universe_id!=latest.universe_id or msg.instance_id!=latest.instance_id or msg.epoch!=latest.epoch:return
	var row:Array=msg.motion
	if row.size()!=7:return
	var id:=int(row[0])
	var tick:=int(msg.tick)
	# 快速包没有完整角色快照，不能用其位置或 ACK 覆盖本机碰撞和输入重放。
	if id==int(latest.self) or id not in PackedInt64Array(latest.players):return
	if tick<=int(last_ticks.get(id,-1)):return
	frame.record_remote_motion(row,tick)
	record_pose(id,tick,row[1],row[2],row[3])

func record_pose(id:int,tick:int,p:Array,f:Array,foot:Array)->void:
	last_ticks[id]=tick
	if not tracks.has(id):tracks[id]=preload("res://simulation/remote_track.gd").new()
	var track=tracks[id]
	var pose:=[Vector3(p[0],p[1],p[2]),Vector3(f[0],f[1],f[2]),Vector3(foot[0],foot[1],foot[2])]
	track.push(tick,{id:pose},Time.get_ticks_usec()*.000001)

func merge(packet:Dictionary)->void:
	var players:=PackedInt64Array(packet.players)
	# 两条链路填入同一个远端播放时钟，切换时保留已缓冲的轨迹。
	for actor in packet.actors:
		var id:=int(actor[0])
		if id!=int(packet.self) and id in players and int(packet.tick)>int(last_ticks.get(id,-1)):
			record_pose(id,int(packet.tick),actor[1],actor[2],actor[7])
	for id in tracks.keys():
		if id not in players or id==int(packet.self):
			tracks.erase(id)
			last_ticks.erase(id)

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
		if frame.state.combat_actors.has(id):frame.state.combat_actors[id].world_origin=a[2].lerp(b[2],alpha)
