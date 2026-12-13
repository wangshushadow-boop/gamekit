extends RefCounted
# 网络帧提供可见事实及完整本机角色快照；C++ 负责角色模拟。
var catalog:=NautilusBridge.new()
var rules:=preload("live_rules.gd").new()
var state:Dictionary
var feedback_tick:=-1
var last_impact_id:=0
var pending_feedback:=empty_feedback()
var actor_cache:Dictionary={}
var collider_ticks:Dictionary={}
var combat_cache:Dictionary={}
var remote_tracks:Dictionary={}
var timeline=preload("res://simulation/motion_timeline.gd").new()
var actions:=preload("res://simulation/action_playback.gd").new()
var terrain:Dictionary
var scenery:Array

enum Delivery { INVALID, STALE, BASELINE, UPDATE }

# 在变更规则、资产回执及表现缓存前统一判定。不同实例的 tick 不可直接比较。
static func delivery(packet:Dictionary,latest:Dictionary)->Delivery:
	if not packet.has_all(["epoch","universe_id","instance_id","scene_kind","player_id","self","tick","rules_revision","ack","reliable_ack"]):return Delivery.INVALID
	if int(packet.epoch)<1 or int(packet.tick)<0 or int(packet.scene_kind) not in [0,1,2,3]:return Delivery.INVALID
	if latest.is_empty():return Delivery.BASELINE
	if int(packet.epoch)<int(latest.epoch):return Delivery.STALE
	if packet.player_id!=latest.player_id:return Delivery.INVALID
	if int(packet.epoch)>int(latest.epoch):return Delivery.BASELINE
	if packet.universe_id!=latest.universe_id or packet.instance_id!=latest.instance_id or packet.scene_kind!=latest.scene_kind or packet.self!=latest.self:
		return Delivery.INVALID
	if int(packet.tick)<=int(latest.tick):return Delivery.STALE
	if int(packet.rules_revision)<int(latest.rules_revision) or int(packet.ack)<int(latest.ack) or int(packet.reliable_ack)<int(latest.reliable_ack):
		return Delivery.INVALID
	return Delivery.UPDATE

func start()->bool:
	if catalog.start(load("res://data_paths.gd").data_root(),42,0,22,true)!=0:return false
	state=catalog.snapshot()
	return not state.is_empty()

static func vec(v:Variant)->Vector3:
	return v if v is Vector3 else Vector3(v[0],v[1],v[2])

func combat(x:Dictionary)->Dictionary:
	var gear:Dictionary=catalog.gear_info(int(x.gear))
	var attack:Dictionary={
		"stage":int(x.stage),"gear":int(x.gear),"serial":int(x.serial),"pose_phase":x.pose_phase,
		"combo_step":int(x.combo_step),"buffered":bool(x.buffered),"heavy":bool(x.heavy),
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

func record_remote_motion(row:Array,tick:int)->void:
	if actor_cache.has(int(row[0])):timeline.record_remote_motion(row,tick)

func apply_rules(packet:Dictionary)->bool:
	if not rules.sync(packet):return false
	if rules.native_changed:
		# 目录只为客户端提供查询，整批加载可避免迟加入时出现跨文档引用的中间状态。
		var next:=NautilusBridge.new()
		if next.start(rules.directory.get_current_dir(),42,0,22,true)!=0:return false
		catalog=next
	return true

static func empty_feedback()->Dictionary:
	return {"impacts":[],"action_results":[],"action_feedback_dropped":0}

func reset_feedback()->void:
	feedback_tick=-1
	last_impact_id=0
	pending_feedback=empty_feedback()

# 实例之间只复用规则和目录；离开地表时立即释放预测器和远端轨迹。
func reset_surface()->void:
	reset_feedback()
	terrain={}
	scenery=[]
	actor_cache.clear()
	collider_ticks.clear()
	combat_cache.clear()
	remote_tracks.clear()
	state.actors=[]
	state.sites=[]
	state.combat_actors={}
	timeline=preload("res://simulation/motion_timeline.gd").new()
	actions=preload("res://simulation/action_playback.gd").new()

func take_feedback()->Dictionary:
	var batch:=pending_feedback
	pending_feedback=empty_feedback()
	return batch

# 可靠帧按固定步交接。只在这里接收权威事件，预测纠偏与重复绘制均不发布反馈。
func record_feedback(packet:Dictionary)->bool:
	var tick:=int(packet.tick)
	if tick<=feedback_tick:return true
	if not packet.get("impacts") is Array or packet.impacts.size()>256:return false
	var hits:Array=[]
	for x in packet.impacts:
		if not x is Array or x.size()!=12 or int(x[0])<=0 or int(x[1])>tick:return false
		if int(x[1])<=feedback_tick:continue
		for i in [4,5,6]:
			if not x[i] is Array or x[i].size()!=3:return false
		hits.append(x)
	if not packet.action_results is Array or not timeline.record_confirmed_actions(packet.action_results,int(packet.action_results_dropped),tick):return false
	# 同一 tick 的多个请求、提交甚至拒绝可共享 serial，必须整步保留。
	for row in timeline.confirmed_actions:
		if row.tick>feedback_tick:pending_feedback.action_results.append(row)
	pending_feedback.action_feedback_dropped+=timeline.action_feedback_dropped
	# 服务端队列满时允许个人命中替换较早的旁观事件，先恢复事件顺序再去重。
	hits.sort_custom(func(a,b):return a[0]<b[0])
	for x in hits:
		if int(x[0])<=last_impact_id:continue
		last_impact_id=int(x[0])
		pending_feedback.impacts.append({"event_id":last_impact_id,"tick":int(x[1]),"attacker_id":int(x[2]),"target_id":int(x[3]),
			"p":vec(x[4]),"direction":vec(x[5]),"contact_world":vec(x[6]),"damage":x[7],
			"flags":int(x[8]),"attacker_kind":int(x[9]),"target_kind":int(x[10]),"gear":int(x[11])})
	feedback_tick=tick
	return true

func apply(packet:Dictionary)->bool:
	if not apply_rules(packet):return false
	# 所有空间共享配置版本，只有地表帧带角色预测快照。
	if int(packet.scene_kind)!=0:return true
	if not packet.has_all(["actor_simulation","reliable_ack","aim_ack","aim_rejected","aim_error","instance_id","epoch","action_results","action_results_dropped"]):return false
	if not packet.actor_simulation is String or packet.actor_simulation.is_empty():return false
	if packet.has("map"):
		var map:Dictionary=packet.map
		var same_world:bool=not terrain.is_empty() and int(state.get("instance_id",-1))==int(packet.instance_id) and int(state.get("scene_epoch",-1))==int(packet.epoch)
		# 地形渲染和预测碰撞必须使用同一版地表，旧版本不允许覆盖当前实例。
		if not map.has_all(["collision_revision","width","height","terrain"]):return false
		if same_world and int(map.collision_revision)<int(state.collision_revision):return false
		if int(map.width)<=0 or int(map.height)<=0 or map.terrain.size()!=int(map.width)*int(map.height):return false
		if not same_world and not terrain.is_empty():reset_surface()
		if not timeline.configure(map,same_world,rules.directory.get_current_dir(),rules.revision):return false
		terrain=catalog.terrain()
		terrain.width=int(map.width)
		terrain.height=int(map.height)
		state.collision_revision=int(map.collision_revision)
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
		for row in map.resources:state.resources.append({"id":int(row[3]),"p":vec(row[0]),"kind":int(row[1]),"ready":0})
		state.seed=int(map.seed)
		state.planet_id=int(map.planet_id)
		state.instance_id=int(packet.instance_id)
		state.scene_epoch=int(packet.epoch)
		state.style=int(map.style)
		state.planet_type_id=int(map.planet_type_id)
		state.radius=map.radius
		if not same_world:state.actors=[]
	if terrain.is_empty() or packet.resources.size()!=state.resources.size():return false
	# 可靠帧中的缺行表示本档尚未到期；只有明确离场才删除。
	if packet.has("sites"):
		if not packet.sites is Array:return false
		for row in packet.sites:
			if not row is Array or row.size()!=5:return false
			if int(row[0])<=0 or int(row[2])<=0:return false
			for cell in [int(row[3]),int(row[4])]:
				if cell<0 or cell>=56 or int(row[2])-1+(cell>>3)*int(terrain.width)+cell%8>=terrain.directions.size():return false
		state.sites=packet.sites
	for id in packet.left:
		actions.samples.erase(int(id))
		actor_cache.erase(int(id))
		collider_ticks.erase(int(id))
		combat_cache.erase(int(id))
		remote_tracks.erase(int(id))
	for x in packet.actors:
		if not x is Array or x.size()!=11:return false
		var id:=int(x[0])
		collider_ticks[id]=int(packet.tick)
		actor_cache[id]=x.duplicate(true)
	if timeline.rules_revision==rules.revision:
		timeline.advance_to(clock())
		if timeline.failed:return false
	elif not timeline.load_rules(rules.directory.get_current_dir(),rules.revision):return false
	for x in packet.combat:
		var id:=int(x.id)
		combat_cache[id]=combat(x)
		if id!=int(packet.self):actions.record(id,combat_cache[id],int(packet.tick))
	var actors:Array=[]
	# 本机排第一，队友排在 NPC 后面，增减玩家时可以保留地形和 NPC 模型。
	var partners:Array=[]
	var players:=PackedInt64Array(packet.players)
	for x in actor_cache.values():
		var row:Dictionary={"id":int(x[0]),"p":vec(x[1]),"f":vec(x[2]),"kind":int(x[3]),"mode":int(x[4]),"hp":x[5],"max_hp":x[6],"attackable":bool(x[10])}
		if row.id==int(packet["self"]):actors.push_front(row)
		elif row.id in players:partners.append(row)
		else:actors.append(row)
	actors.append_array(partners)
	var previous:Dictionary={}
	for old in state.actors:previous[old.id]=old
	state.actors=actors
	state.combat_actors={}
	# 插值只改本帧的表现副本，不把远端插值位置写回下一次可靠采样。
	for id in combat_cache:state.combat_actors[id]=combat_cache[id].duplicate()
	if actors.is_empty() or actors[0].id!=int(packet["self"]) or not combat_cache.has(actors[0].id):return false
	var local:Dictionary=actors[0]
	state.combat_actors[local.id].quickbar=combat_cache[local.id].quickbar.duplicate()
	var before:Dictionary=previous.get(local.id,local)
	state.combat_actors[local.id].walk_direction=local_walk_direction(before.p,local.p,local.f)
	# 权威世界样本只记录同 tick 已知事实；快速位置包另行按 tick 叠加。
	var nearby:Array=[]
	for row in actor_cache.values():
		if int(row[0])!=local.id:nearby.append(row)
	timeline.record_world(int(packet.tick),packet.buildings,nearby,packet.resources,collider_ticks)
	var local_fighter:Dictionary=state.combat_actors[local.id]
	# 被拒绝的瞄准不参与预测重放，成功与失败序号对表现层分别可见。
	state.aim_ack=int(packet.aim_ack)
	state.aim_rejected=int(packet.aim_rejected)
	state.aim_error=int(packet.aim_error)
	var aim_resolved:=maxi(state.aim_ack,state.aim_rejected)
	if not timeline.confirm(local.id,local_fighter.world_origin,int(packet.ack),int(packet.reliable_ack),aim_resolved,
		int(packet.tick),clock(),packet.actor_simulation,int(packet.rules_revision)):return false
	# 各实体按实际收到的采样推进插值时钟，低频角色不会被重复的旧位置打断。
	for x in packet.actors:
		var id:=int(x[0])
		# 在线玩家由 motion_channel 合并两条通道，避免同一角色运行两个插值时钟。
		if id==local.id or id in players:
			remote_tracks.erase(id)
			continue
		if not remote_tracks.has(id):remote_tracks[id]=preload("res://simulation/remote_track.gd").new()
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
	for x in packet.bushes:state.bushes.append({"id":int(x[2]),"p":vec(x[0]),"ready":x[1]})
	state.buildings=[]
	for x in packet.buildings:state.buildings.append({"id":int(x[0]),"kind":int(x[1]),"p":vec(x[2]),"f":vec(x[3])})
	state.arrows=[]
	for x in packet.arrows:state.arrows.append({"id":int(x[0]),"p":vec(x[1]),"direction":vec(x[2])})
	return record_feedback(packet)

static func clock()->float:
	return Time.get_ticks_usec()*.000001

func predict(seq:int,move:Vector3,face:Vector3,flags:int,action:int=0,target:int=0,item:int=0)->void:
	timeline.input(seq,move,face,flags,clock(),action,target,item)

func cancel_prediction(seq:int)->void:
	timeline.input(seq,Vector3.ZERO,Vector3.ZERO,0,clock(),1002)

func interpolate(dt:float,now:float)->void:
	var local:Dictionary=state.actors[0]
	var fighter:Dictionary=state.combat_actors[local.id]
	fighter.world_origin=timeline.display(now)
	local.p=timeline.prediction_state.get("p",fighter.world_origin.normalized())
	local.f=timeline.facing
	state.world_origin=fighter.world_origin
	fighter.height=float(timeline.prediction_state.get("height",fighter.height))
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
