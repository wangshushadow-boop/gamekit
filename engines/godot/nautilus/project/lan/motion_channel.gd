extends RefCounted
var seen:Dictionary={}
var tracks:Dictionary={}
var reliable_ticks:Dictionary={}
var local_sample:Dictionary={}
func close()->void:
	clear_tracks()

func clear_tracks()->void:
	local_sample.clear()
	seen.clear()
	tracks.clear()
	reliable_ticks.clear()

func sample(msg:Dictionary,frame,latest:Dictionary)->void:
	if not msg.has("motion") or latest.is_empty():return
	if msg.universe_id!=latest.universe_id or msg.instance_id!=latest.instance_id or msg.epoch!=latest.epoch:return
	var row:Array=msg.motion
	if row.size()!=7:return
	var id:=int(row[0])
	var tick:=int(msg.tick)
	if id not in PackedInt64Array(latest.players) or tick<=int(reliable_ticks.get(id,-1)):return
	if tick<=int(seen.get(id,{}).get("tick",-1)):return
	seen[id]=msg
	if id==int(latest.self):
		record_local(tick,row[3])
	else:
		frame.record_remote_motion(row,tick)
		record_pose(id,tick,row[1],row[2],row[3])

func record_local(tick:int,foot:Array)->void:
	if tick>int(local_sample.get("tick",-1)):
		local_sample={"tick":tick,"foot":Vector3(foot[0],foot[1],foot[2]),"arrival":Time.get_ticks_msec()}

func record_pose(id:int,tick:int,p:Array,f:Array,foot:Array)->void:
	if not tracks.has(id):tracks[id]=preload("remote_track.gd").new()
	var track=tracks[id]
	var pose:=[Vector3(p[0],p[1],p[2]),Vector3(f[0],f[1],f[2]),Vector3(foot[0],foot[1],foot[2])]
	track.push(tick,{id:pose},Time.get_ticks_usec()*.000001)

func merge(packet:Dictionary)->void:
	var players:=PackedInt64Array(packet.players)
	for id in packet.left:reliable_ticks.erase(int(id))
	# 两条链路填入同一个远端播放时钟，切换时保留已缓冲的轨迹。
	var feet:={}
	for fighter in packet.combat:feet[int(fighter.id)]=fighter.world_origin
	if feet.has(int(packet.self)):record_local(int(packet.tick),feet[int(packet.self)])
	for actor in packet.actors:
		var id:=int(actor[0])
		if id in players:reliable_ticks[id]=int(packet.tick)
		if id!=int(packet.self) and id in players and feet.has(id):
			record_pose(id,int(packet.tick),actor[1],actor[2],feet[id])
	for id in tracks.keys():
		if id not in players:tracks.erase(id)
	# 只清理离场轨迹；不把更新的实时坐标写回可靠世界快照。
	for id in seen.keys():
		if id not in players:seen.erase(id)

func interpolate(frame,dt:float)->void:
	# 连续前进时，显示进度至少跟上服务端已经走到的位置。完整模拟仍由可靠基线恢复。
	if not local_sample.is_empty() and Time.get_ticks_msec()-int(local_sample.arrival)<250:
		var direction:Vector3=frame.timeline.movement.normalized()
		var foot:Vector3=frame.state.world_origin
		var delta:Vector3=local_sample.foot-foot
		var advance:=delta.dot(direction)
		if advance>0 and delta.length()<3:
			foot+=direction*advance
			frame.state.world_origin=foot
			frame.state.actors[0].p=foot.normalized()
			frame.state.combat_actors[frame.state.actors[0].id].world_origin=foot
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
