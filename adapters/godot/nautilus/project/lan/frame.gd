extends RefCounted
# 网络只传动态量。模板和视觉定义来自同版数据，不推进本地模拟。
var catalog:=NautilusBridge.new()
var state:Dictionary
var impacts:Array=[]
var motion:Dictionary={}
var elapsed:=0.0

func start()->bool:
	if catalog.start(load("res://main.gd").data_root(),42,1,22,true)!=0:return false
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
	return {"attack":attack,"height":x.height_m,"stance":int(x.stance),"moving":bool(x.moving),
		"dodge_phase":x.dodge_phase,"bow_aim":bool(int(x.flags)&16),
		"world_origin":vec(x.world_origin),"action_direction":vec(x.action_direction),
		"guard_phase":x.guard_phase,"guard_gear":int(x.guard_gear),"guard_animation":x.guard_animation,
		"aim_animation":x.aim_animation,"switch_animation":x.switch_animation,
		"primary_binding":{"kind":int(x.primary_binding),"gear":int(x.primary_gear),"info":catalog.gear_info(int(x.primary_gear))},
		"secondary_binding":{"kind":int(x.secondary_binding),"gear":int(x.secondary_gear),"info":catalog.gear_info(int(x.secondary_gear))},
		"quickbar":{"phase":x.switch_phase,"held_info":held},"equipment_visuals":visuals}

func apply(packet:Dictionary)->bool:
	if packet.resources.size()!=state.resources.size():return false
	var actors:Array=[]
	# 本机排第一，队友固定排最后。重生只更换 ID，不扰动 NPC 的模型顺序。
	var partner:Dictionary={}
	for x in packet.actors:
		var row:Dictionary={"id":int(x[0]),"p":vec(x[1]),"f":vec(x[2]),"kind":int(x[3]),"mode":int(x[4]),"hp":x[5],"max_hp":x[6]}
		if row.id==int(packet["self"]):actors.push_front(row)
		elif row.id==int(packet.teammate):partner=row
		else:actors.append(row)
	if not partner.is_empty():actors.append(partner)
	var previous:Dictionary={}
	for old in state.actors:previous[old.id]=old
	var origins:Dictionary=state.combat_actors
	state.actors=actors
	state.combat_actors={}
	for x in packet.combat:state.combat_actors[int(x.id)]=combat(x)
	motion.clear()
	elapsed=0.0
	for row in actors:
		if not previous.has(row.id):continue
		var old:Dictionary=previous[row.id]
		if old.p.distance_to(row.p)*state.radius>4.0:continue
		var track:Array=[old.p,row.p,old.f,row.f]
		if origins.has(row.id) and state.combat_actors.has(row.id):
			track.append(origins[row.id].world_origin)
			track.append(state.combat_actors[row.id].world_origin)
		motion[row.id]=track
	state.merge(state.combat_actors[actors[0].id],true)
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

# 仅平滑挥击以外的位置与朝向，血量和物品始终取最新快照。
func interpolate(dt:float)->void:
	elapsed+=dt
	var blend:=minf(elapsed/0.06,1.0)
	for row in state.actors:
		if not motion.has(row.id):continue
		var track:Array=motion[row.id]
		if track.size()==6:
			var fighter:Dictionary=state.combat_actors[row.id]
			if fighter.attack.stage!=0:continue
			fighter.world_origin=track[4].lerp(track[5],blend)
		row.p=track[0].lerp(track[1],blend).normalized()
		if track[2].dot(track[3])>0:
			row.f=track[2].lerp(track[3],blend).slide(row.p).normalized()
