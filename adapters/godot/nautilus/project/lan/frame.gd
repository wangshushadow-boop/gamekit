extends RefCounted
# 网络只传动态量。模板和视觉定义来自同版数据，不推进本地模拟。
var catalog:=NautilusBridge.new()
var state:Dictionary
var impacts:Array=[]
var actor_cache:Dictionary={}
var combat_cache:Dictionary={}
var remote_tracks:Dictionary={}
var timeline=preload("motion_timeline.gd").new()
var actions:=preload("action_playback.gd").new()
var static_obstacles:Array=[]
var map_obstacles:Array=[]
var sprint_speed:float
var crouch_speed:float
var player_radius:float
var terrain:Dictionary
var scenery:Array

func start()->bool:
	if catalog.start(load("res://data_paths.gd").data_root(),42,1,22,true)!=0:return false
	state=catalog.snapshot()
	return not state.is_empty()

static func vec(v:Array)->Vector3:
	return Vector3(v[0],v[1],v[2])

func combat(x:Dictionary)->Dictionary:
	var gear:Dictionary=catalog.gear_info(int(x.gear))
	var attack:Dictionary={
		"stage":int(x.stage),"gear":int(x.gear),"serial":int(x.serial),"pose_phase":x.pose_phase,
		"elapsed_s":x.elapsed_s,"duration_s":x.duration_s,"windup_s":x.windup_s,"active_s":x.active_s,
		"attack_charge_phase":x.charge,"attack_prepare_fraction":x.prepare,"jump_charge_phase":x.jump,
		"evade_direction":vec(x.evade_direction),"animation":x.animation,
		"projectile":gear.get("projectile",false),"blade":gear.get("blade",""),
		"socket":gear.get("attack_socket",0),"visual":gear.get("visual","")}
	var held:Dictionary=catalog.gear_info(int(x.gears[0]))
	var visuals:Array=[]
	for i in x.gears.size():
		if x.gears[i]==0 or (i==1 and held.get("occupies_off_hand",false)):continue
		visuals.append(catalog.gear_info(int(x.gears[i])).get("visual",""))
	return {"attack":attack,"input_flags":int(x.flags),"height":x.height_m,"stance":int(x.stance),"moving":bool(x.moving),
		"dodge_phase":x.dodge_phase,"bow_aim":bool(int(x.flags)&16),
		"world_origin":vec(x.world_origin),"action_direction":vec(x.action_direction),
		"guard_phase":x.guard_phase,"guard_gear":int(x.guard_gear),"guard_animation":x.guard_animation,
		"aim_animation":x.aim_animation,"switch_animation":x.switch_animation,
		"primary_binding":{"kind":int(x.primary_binding),"gear":int(x.primary_gear),"info":catalog.gear_info(int(x.primary_gear))},
		"secondary_binding":{"kind":int(x.secondary_binding),"gear":int(x.secondary_gear),"info":catalog.gear_info(int(x.secondary_gear))},
		"quickbar":{"phase":x.switch_phase,"held_info":held},"equipment_visuals":visuals}

func inventory(packet:Dictionary)->Dictionary:
	var items:Array=[]
	for row in packet.items:
		items.append({"id":int(row[0]),"definition":row[1],"name":row[2],"quantity":int(row[3]),
			"slot":int(row[4]),"target_slot":int(row[5]),"bag_index":int(row[6]),"slot_index":int(row[7])})
	return {"items":items,"slots":int(packet.bag_slots),"bag_count":packet.bag_names.size(),"bag_names":packet.bag_names}

# 本机角色按服务器采样间的实际位移选择步态，同一采样之间的渲染帧沿用该方向。
func local_walk_direction(before:Vector3,after:Vector3,facing:Vector3)->int:
	var delta:Vector3=(after-before)*float(state.radius)
	if delta.length_squared()<0.000001:return 0
	return -1 if delta.dot(facing) < -0.001 else 1

func apply_motion(row:Array,tick:int)->void:
	if state.actors.is_empty() or state.actors[0].id!=int(row[0]):return
	if tick<=timeline.confirmed_tick:return
	var actor:Dictionary=state.actors[0]
	var fighter:Dictionary=state.combat_actors[actor.id]
	var before:Vector3=actor.p
	timeline.confirm(actor.id,vec(row[3]),vec(row[2]),int(row[5]),tick,clock())
	actor.p=vec(row[1])
	actor.f=vec(row[2])
	fighter.walk_direction=local_walk_direction(before,actor.p,actor.f)
	fighter.world_origin=vec(row[3])
	fighter.height=float(row[4])
	state.world_origin=fighter.world_origin
	state.height=fighter.height

func apply(packet:Dictionary)->bool:
	if not packet.has_all(["action_gates","pose_gates","preview_airborne"]):return false
	for rows in [packet.action_gates,packet.pose_gates]:
		if not rows is Array:return false
		for row in rows:
			if not row is Array or row.size()!=9:return false
	if packet.has("map"):
		actor_cache.clear()
		combat_cache.clear()
		remote_tracks.clear()
		var map:Dictionary=packet.map
		timeline=preload("motion_timeline.gd").new()
		actions=preload("action_playback.gd").new()
		timeline.radius=map.radius
		player_radius=map.player_radius
		sprint_speed=map.sprint_speed
		crouch_speed=map.crouch_speed
		map_obstacles=map.scenery+map.resources
		update_prediction_config([sprint_speed,crouch_speed,player_radius],true)
		terrain=catalog.terrain()
		if map.terrain.size()!=terrain.heights.size():return false
		var heights:=PackedFloat32Array()
		var surfaces:=PackedInt32Array()
		for sample in map.terrain:
			heights.append(sample[0])
			surfaces.append(int(sample[1]))
		terrain.heights=heights
		terrain.surfaces=surfaces
		scenery=[]
		for row in map.scenery:scenery.append({"p":vec(row[0]),"kind":int(row[1]),"radius":row[2]})
		state.resources=[]
		for row in map.resources:state.resources.append({"p":vec(row[0]),"kind":int(row[1]),"ready":0})
		state.seed=int(map.seed)
		state.planet_id=int(map.planet_id)
		state.style=int(map.style)
		state.radius=map.radius
		state.actors=[]
	if terrain.is_empty() or packet.resources.size()!=state.resources.size():return false
	# 可靠帧中的缺行表示本档尚未到期；只有明确离场才删除。
	for id in packet.left:
		actions.samples.erase(int(id))
		actions.last_pose.erase(int(id))
		actor_cache.erase(int(id))
		combat_cache.erase(int(id))
		remote_tracks.erase(int(id))
	for x in packet.actors:actor_cache[int(x[0])]=x
	if packet.has("action_config"):actions.config=packet.action_config
	for x in packet.combat:
		var id:=int(x.id)
		combat_cache[id]=combat(x)
		actions.record(id,combat_cache[id],int(packet.tick),clock())
		if id==int(packet["self"]):
			var ack:=int(packet.get("reliable_ack",0))
			actions.confirm(ack)
			actions.update_permissions(packet,float(x.height_m),timeline)
			timeline.confirm_action(ack,int(x.stance),float(x.height_m))
	var actors:Array=[]
	# 本机排第一，队友排在 NPC 后面，增减玩家时可以保留地形和 NPC 模型。
	var partners:Array=[]
	var players:=PackedInt64Array(packet.players)
	for x in actor_cache.values():
		var row:Dictionary={"id":int(x[0]),"p":vec(x[1]),"f":vec(x[2]),"kind":int(x[3]),"mode":int(x[4]),"hp":x[5],"max_hp":x[6]}
		if row.id==int(packet["self"]):actors.push_front(row)
		elif row.id in players:partners.append(row)
		else:actors.append(row)
	actors.append_array(partners)
	var previous:Dictionary={}
	for old in state.actors:previous[old.id]=old
	state.actors=actors
	state.combat_actors=combat_cache
	var local:Dictionary=actors[0]
	var before:Dictionary=previous.get(local.id,local)
	state.combat_actors[local.id].walk_direction=local_walk_direction(before.p,local.p,local.f)
	# 预测最多前推 250 ms，仅检查足够覆盖这段路程的障碍。
	var range_m:=maxf(float(packet.attributes.speed),sprint_speed)*.4+2.
	timeline.obstacles.clear()
	for obstacle in static_obstacles:
		if local.p.distance_to(obstacle[0])<sqrt(obstacle[1])+range_m/timeline.radius:
			timeline.obstacles.append(obstacle)
	for x in packet.buildings:timeline.obstacles.append(circle(vec(x[2]),x[4]))
	for row in actors:
		var fighter:Dictionary=state.combat_actors.get(row.id,{})
		if row.id==local.id:
			timeline.confirm(row.id,fighter.world_origin,row.f,int(packet.ack),int(packet.get("local_motion_tick",packet.tick)),clock())
		else:
			if row.kind==0 and row.mode!=6:timeline.obstacles.append(circle(row.p,player_radius))
	# 各实体按实际收到的采样推进插值时钟，低频角色不会被重复的旧位置打断。
	for x in packet.actors:
		var id:=int(x[0])
		if id==local.id:continue
		if not remote_tracks.has(id):remote_tracks[id]=preload("motion_timeline.gd").new()
		var fighter:Dictionary=state.combat_actors.get(id,{})
		remote_tracks[id].push(int(packet.tick),{id:[vec(x[1]),vec(x[2]),fighter.get("world_origin",Vector3.ZERO)]},clock())
	state.merge(state.combat_actors[actors[0].id],true)
	state.attributes=packet.attributes
	state.movement_scale=float(packet.movement_scale)
	state.surface_scale=float(packet.surface_scale)
	state.shop.gold=int(packet.gold)
	state.friendship=int(packet.friendship)
	state.berries=0
	state.seeds=0
	for item in packet.items:
		match str(item[1]):
			"nautilus_berry":state.berries+=int(item[3])
			"nautilus_seed":state.seeds+=int(item[3])
	var bar:Dictionary=state.quickbar
	bar.slots=PackedInt64Array(packet.slots)
	bar.slot_info=[]
	for gear in packet.slot_gears:bar.slot_info.append(catalog.gear_info(int(gear)))
	bar.primary_binding=state.primary_binding
	bar.secondary_binding=state.secondary_binding
	bar.pending_item=int(packet.pending_item)
	bar.held_item=0
	bar.off_hand_item=0
	for item in packet.items:
		if int(item[4])==0:bar.held_item=int(item[0])
		elif int(item[4])==1:bar.off_hand_item=int(item[0])
	state.tick=int(packet.tick)
	state.day=packet.day
	state.weather=int(packet.weather)
	for i in packet.resources.size():state.resources[i].ready=packet.resources[i]
	state.bushes=[]
	for x in packet.bushes:state.bushes.append({"p":vec(x[0]),"ready":x[1]})
	state.buildings=[]
	for x in packet.buildings:state.buildings.append({"id":int(x[0]),"kind":int(x[1]),"p":vec(x[2]),"f":vec(x[3])})
	state.arrows=[]
	for x in packet.arrows:state.arrows.append({"id":int(x[0]),"p":vec(x[1]),"direction":vec(x[2])})
	for x in packet.impacts:
		impacts.append({"event_id":int(x[0]),"tick":int(x[1]),"attacker_id":int(x[2]),"target_id":int(x[3]),
			"p":vec(x[4]),"direction":vec(x[5]),"contact_world":vec(x[6]),"damage":x[7],
			"flags":int(x[8]),"attacker_kind":int(x[9]),"target_kind":int(x[10]),"gear":int(x[11])})
	return true

static func clock()->float:
	return Time.get_ticks_usec()*.000001

func update_prediction_config(values:Array,rebuild:bool=false)->void:
	sprint_speed=float(values[0])
	crouch_speed=float(values[1])
	if rebuild or player_radius!=float(values[2]):
		player_radius=float(values[2])
		static_obstacles.clear()
		for x in map_obstacles:static_obstacles.append(circle(vec(x[0]),x[2]))

func circle(p:Vector3,r:float)->Array:
	return [p,pow((r+player_radius)/timeline.radius,2)]

func predict(seq:int,move:Vector3,face:Vector3,flags:int,action:int=0,packet:Dictionary={},item:int=0)->void:
	var now:=clock()
	actions.input(seq,action,flags,move,packet,state,now,timeline,item)
	if action!=0:return
	var speed:float=state.attributes.speed
	if flags&actions.preview_flags&1:speed=sprint_speed
	if flags&actions.preview_flags&(2|16) or state.stance==3:speed=crouch_speed
	speed*=state.movement_scale*state.surface_scale
	if state.dodge_phase>=0:speed=0
	timeline.input(seq,move*speed,face,now)

func interpolate(dt:float,now:float)->void:
	var local:Dictionary=state.actors[0]
	var fighter:Dictionary=state.combat_actors[local.id]
	fighter.world_origin=timeline.display(now)
	local.p=fighter.world_origin.normalized()
	local.f=timeline.facing
	state.world_origin=fighter.world_origin
	if not timeline.movement.is_zero_approx():
		# 横移方向接近垂直时，球面投影的微小波动不应反转步行动画。
		fighter.walk_direction=-1 if timeline.movement.normalized().dot(local.f) < -0.1 else 1
	for row in state.actors:
		var track=remote_tracks.get(row.id)
		if track==null or track.samples.size()<2:continue
		var alpha:float=track.render_time(dt)
		var first:Array=track.samples[0][1][row.id]
		var second:Array=track.samples[1][1][row.id]
		if first.is_empty() or second.is_empty():continue
		if first[0].distance_to(second[0])*state.radius>4:continue
		row.p=first[0].lerp(second[0],alpha).normalized()
		row.f=first[1].slerp(second[1],alpha).slide(row.p).normalized()
		if state.combat_actors.has(row.id):
			state.combat_actors[row.id].world_origin=first[2].lerp(second[2],alpha)
