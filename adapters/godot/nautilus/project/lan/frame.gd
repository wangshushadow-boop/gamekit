extends RefCounted
# 网络只传动态量。模板和视觉定义来自同版数据，不推进本地模拟。
var catalog:=NautilusBridge.new()
var state:Dictionary
var impacts:Array=[]
var actor_cache:Dictionary={}
var collider_ticks:Dictionary={}
var collision_buildings:Array=[]
var combat_cache:Dictionary={}
var remote_tracks:Dictionary={}
var timeline=preload("motion_timeline.gd").new()
var actions:=preload("action_playback.gd").new()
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
	if row.size()!=8 or not row[7] is Array or row[7].size()!=20:return
	if state.actors.is_empty() or state.actors[0].id!=int(row[0]):return
	if tick<=timeline.confirmed_tick:return
	var actor:Dictionary=state.actors[0]
	var fighter:Dictionary=state.combat_actors[actor.id]
	var before:Vector3=actor.p
	timeline.confirm(actor.id,vec(row[3]),vec(row[1]),vec(row[2]),int(row[5]),int(row[6]),tick,clock(),row[7])
	actor.p=vec(row[1])
	actor.f=vec(row[2])
	fighter.walk_direction=local_walk_direction(before,actor.p,actor.f)
	fighter.world_origin=vec(row[3])
	fighter.height=float(row[4])
	state.world_origin=fighter.world_origin
	state.height=fighter.height

func update_colliders()->bool:
	var nearby:Array=[]
	for row in actor_cache.values():
		if int(row[0])!=timeline.actor_id and float(row[5])>0:nearby.append(row)
	return timeline.update_scene(collision_buildings,nearby)

func apply_remote_motion(row:Array,tick:int)->void:
	var id:=int(row[0])
	if not actor_cache.has(id) or tick<=int(collider_ticks.get(id,-1)):return
	var actor:Array=actor_cache[id]
	actor[1]=row[1]
	actor[2]=row[2]
	actor[7]=row[3]
	collider_ticks[id]=tick

func apply(packet:Dictionary)->bool:
	if not packet.has_all(["action_gates","pose_gates","preview_airborne","local_motion"]):return false
	if not packet.local_motion is Array or packet.local_motion.size()!=20:return false
	for rows in [packet.action_gates,packet.pose_gates]:
		if not rows is Array:return false
		for row in rows:
			if not row is Array or row.size()!=21:return false
	if packet.has("map"):
		var map:Dictionary=packet.map
		var same_world:bool=not terrain.is_empty() and int(state.planet_id)==int(map.planet_id) and int(state.seed)==int(map.seed)
		if not same_world:
			actor_cache.clear()
			collider_ticks.clear()
			combat_cache.clear()
			remote_tracks.clear()
			timeline=preload("motion_timeline.gd").new()
			actions=preload("action_playback.gd").new()
		if not map.has("gravity") or not timeline.configure(map):return false
		player_radius=map.player_radius
		sprint_speed=map.sprint_speed
		crouch_speed=map.crouch_speed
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
		if not same_world:state.actors=[]
	if terrain.is_empty() or packet.resources.size()!=state.resources.size():return false
	# 可靠帧中的缺行表示本档尚未到期；只有明确离场才删除。
	for id in packet.left:
		actions.samples.erase(int(id))
		actions.last_pose.erase(int(id))
		actor_cache.erase(int(id))
		collider_ticks.erase(int(id))
		combat_cache.erase(int(id))
		remote_tracks.erase(int(id))
	for x in packet.actors:
		if not x is Array or x.size()!=10:return false
		var id:=int(x[0])
		if actor_cache.has(id) and int(collider_ticks.get(id,-1))>int(packet.tick):
			var old_row:Array=actor_cache[id]
			x[1]=old_row[1]
			x[2]=old_row[2]
			x[7]=old_row[7]
		else:collider_ticks[id]=int(packet.tick)
		actor_cache[id]=x
	if packet.has("action_config"):
		actions.config=packet.action_config
		if timeline.predictor==null or timeline.predictor.motion_scene_gravity(float(actions.config.gravity))!=0:return false
	if packet.has("movement_config"):update_prediction_config(packet.movement_config)
	if actions.config.is_empty():return false
	timeline.update_rules(float(packet.attributes.speed),sprint_speed,crouch_speed,actions.config)
	for x in packet.combat:
		var id:=int(x.id)
		combat_cache[id]=combat(x)
		actions.record(id,combat_cache[id],int(packet.tick),clock())
		if id==int(packet["self"]):
			var ack:=int(packet.get("reliable_ack",0))
			actions.confirm(ack,int(packet.ack))
			actions.update_permissions(packet,float(x.height_m),timeline)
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
	# 先推进旧场景，再更新碰撞形状；自身不加入局部障碍。
	timeline.advance_to(clock())
	collision_buildings=packet.buildings
	var self_row:Array=actor_cache[local.id]
	timeline.body_radius=float(self_row[8])
	timeline.body_height=float(self_row[9])
	var nearby:Array=[]
	for row in actor_cache.values():
		if int(row[0])!=local.id and float(row[5])>0:nearby.append(row)
	if not timeline.update_scene(collision_buildings,nearby):return false
	var local_motion:Array=packet.local_motion
	var local_fighter:Dictionary=state.combat_actors[local.id]
	timeline.confirm(local.id,local_fighter.world_origin,local.p,local.f,int(packet.ack),
		int(packet.get("local_motion_reliable_ack",packet.reliable_ack)),int(packet.get("local_motion_tick",packet.tick)),clock(),local_motion)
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

func update_prediction_config(values:Array)->void:
	sprint_speed=float(values[0])
	crouch_speed=float(values[1])
	player_radius=float(values[2])
	timeline.body_radius=player_radius

func predict(seq:int,move:Vector3,face:Vector3,flags:int,action:int=0,packet:Dictionary={},item:int=0)->void:
	var now:=clock()
	timeline.advance_to(now)
	actions.input(seq,action,flags,move,packet,state,now,timeline,item)
	if item:return
	var charge:bool=actions.charge_allowed(flags,move,now,timeline)
	timeline.input(seq,move,face,now,actions.preview_stance,actions.preview_aim,charge)

func cancel_prediction(seq:int)->void:
	var now:=clock()
	actions.cancel()
	timeline.input(seq,Vector3.ZERO,Vector3.ZERO,now)
	timeline.queue_action({"seq":seq,"key":1002,"admitted":true},actions.config,now)

func interpolate(dt:float,now:float)->void:
	var local:Dictionary=state.actors[0]
	var fighter:Dictionary=state.combat_actors[local.id]
	fighter.world_origin=timeline.display(now)
	local.p=timeline.prediction_state.get("p",fighter.world_origin.normalized())
	local.f=timeline.facing
	state.world_origin=fighter.world_origin
	fighter.height=timeline.predicted_height()
	state.height=fighter.height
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
