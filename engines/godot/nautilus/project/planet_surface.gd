extends Node3D
# 地形贴合、静态景物、采集点与建筑共享同一个地表节点。
const Terrain = preload("res://terrain.gd")
const Models = preload("res://models.gd")
const FacilityVisual=preload("res://facility_visual.gd")

var terrain: Terrain
var art: Models
var resources: Array[Node3D] = []
var bushes: Array[Node3D] = []
var buildings := {}
var sites:Dictionary={}
var placement_ghost:Node3D
var ghost_kind:=-1
var ghost_allowed:=false
var next_facility_refresh:=0
var scenery_nodes: Array[Node3D] = []
var residence: Node3D
var scenery_scale := 1.0
var static_batch=preload("res://batch_renderer.gd").new()

func _init(ground: Terrain, models: Models) -> void:
	terrain = ground
	art = models

func pose(node: Node3D,p: Vector3,f: Vector3=Vector3.ZERO,height: float=0) -> void:
	var up:=p.normalized()
	var front:=f.slide(up).normalized()
	if front.length_squared()<.001:
		front=up.cross(Vector3.RIGHT if absf(up.y)>.95 else Vector3.UP).normalized()
	node.transform=Transform3D(Basis(front.cross(up).normalized(),up,-front),terrain.surface_position(up,height))

func spawn(role: String,p: Vector3) -> Node3D:
	var node: Node3D=art.instantiate(role)
	add_child(node)
	pose(node,p)
	if role=="rabbit":
		# 胡萝卜也在模型包围盒内。用待机脚骨定位脚底，保留走动画自身的起伏。
		art.animate(node,["idle"],false,0.0)
		for skeleton:Skeleton3D in node.find_children("*","Skeleton3D",true,false):
			var left:int=art.find_bone(skeleton,["footl"])
			var right:int=art.find_bone(skeleton,["footr"])
			if left<0 or right<0:continue
			var mid:=skeleton.get_bone_global_pose(left).origin.lerp(skeleton.get_bone_global_pose(right).origin,0.5)
			var feet:=node.to_local(skeleton.to_global(mid))
			var model:Node3D=node.get_child(0)
			model.position+=Vector3.UP*float(art.entries[role].height)*0.02-feet
			break
	return node

func building_model(kind:int,style:int)->Node3D:
	var visual:String=art.building_visuals[str(kind)]
	if visual=="bench":return art.instantiate("bench")
	if visual=="cabin":return art.instantiate("cabin" if style==2 else "house")
	return FacilityVisual.create(visual)

# 经营地块按权威地基与入口定位，独立于随身物品放置的设施编号。
func sync_sites(state:Dictionary,data:Dictionary)->bool:
	var present:={}
	for row in state.sites:
		var id:=int(row[0])
		present[id]=true
		if sites.has(id):continue
		var kind:=int(row[1])
		if not art.building_visuals.has(str(kind)):return false
		var cell:=int(row[3])
		var door:=int(row[4])
		var origin:=int(row[2])-1
		var anchor:Vector3=data.directions[origin+(cell>>3)*int(data.width)+cell%8]
		var entrance:Vector3=data.directions[origin+(door>>3)*int(data.width)+door%8]
		var model:=building_model(kind,state.style)
		add_child(model)
		pose(model,anchor,entrance-anchor)
		sites[id]=model
	for id in sites.keys():
		if not present.has(id):
			sites[id].queue_free()
			sites.erase(id)
	return true

func refresh_facility_visuals(game,state:Dictionary)->void:
	var now:=Time.get_ticks_msec()
	if now<next_facility_refresh:return
	next_facility_refresh=now+500
	var player:Vector3=state.actors[0].p
	for row in state.buildings:
		if art.building_visuals[str(row.kind)] not in ["farmland","furnace"] or player.angle_to(row.p)*float(state.radius)>12.0:continue
		var detail:Dictionary=game.facility(row.id)
		if not detail.is_empty() and buildings.has(row.id):
			FacilityVisual.set_phase(buildings[row.id],int(detail.phase))

func show_placement(kind:int,style:int,preview:Dictionary)->void:
	if preview.is_empty():
		if is_instance_valid(placement_ghost):
			placement_ghost.hide()
			placement_ghost.queue_free()
		placement_ghost=null
		ghost_kind=-1
		return
	var rebuild_model:=not is_instance_valid(placement_ghost) or kind!=ghost_kind
	if rebuild_model:
		if is_instance_valid(placement_ghost):placement_ghost.queue_free()
		placement_ghost=building_model(kind,style)
		add_child(placement_ghost)
		ghost_kind=kind
	if rebuild_model or ghost_allowed!=bool(preview.allowed):
		ghost_allowed=preview.allowed
		var material:=FacilityVisual.preview_material(ghost_allowed)
		for mesh:MeshInstance3D in placement_ghost.find_children("*","MeshInstance3D",true,false):
			mesh.material_override=material
			mesh.cast_shadow=GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	pose(placement_ghost,preview.p,preview.f)

func spawn_ground_model(variants: Array[Node], p: Vector3, index: int, height_m: float) -> Node3D:
	var source := variants[index % variants.size()] as MeshInstance3D
	var model := MeshInstance3D.new()
	model.mesh = source.mesh
	# 保留模型导入轴向，按目标高度归一化，并将展示用平移归零。
	var axis := source.transform.basis
	var bounds := Transform3D(axis,Vector3.ZERO)*model.get_aabb()
	var scale_factor := height_m/bounds.size.y
	var foot := bounds.get_center()
	foot.y = bounds.position.y
	model.transform = Transform3D(axis.scaled(Vector3.ONE*scale_factor),-foot*scale_factor)
	var root := Node3D.new()
	root.add_child(model)
	add_child(root)
	pose(root,p)
	root.position = terrain.prop_foot(p.normalized())
	root.rotate_object_local(Vector3.UP,index*2.4)
	return root

func plant_oasis_palms(palms: Array[Node],data: Dictionary,radius: float) -> void:
	# 只在真实水边的陆地格上种棕榈，按米控制间距，避免高纬经线聚集。
	var sites := PackedVector3Array()
	var cols: int = data.width
	for y in range(1,data.height-1):
		for x in range(cols-1):
			var k := y*cols+x
			if data.surfaces[k] != 0: continue
			var neighbors := [k-cols,k+cols,y*cols+posmod(x-1,cols-1),y*cols+posmod(x+1,cols-1)]
			if not neighbors.any(func(i): return data.surfaces[i] in [1,2]): continue
			var theta := PI*y/float(data.height-1)
			var phi := TAU*x/float(cols-1)
			var p := Vector3(sin(theta)*cos(phi),cos(theta),sin(theta)*sin(phi))
			var spaced := true
			for previous in sites:
				if previous.distance_to(p)*radius < 11.0:
					spaced = false
					break
			if spaced:
				scenery_nodes.append(spawn_ground_model(palms,p,k,3.1+0.2*(k%4)))
				sites.append(p)
				if sites.size() == 24: return

func plant_desert_cacti(cacti: Array[Node], data: Dictionary, state: Dictionary) -> void:
	# 由种子在家园外围散布仙人掌，重进星球或恢复存档时不会随玩家位置改变。
	var rng := RandomNumberGenerator.new()
	rng.seed = int(state.seed)
	for i in range(30):
		var phi := rng.randf_range(0.0,TAU)
		var theta := rng.randf_range(7.0,36.0)/float(state.radius)
		var x := roundi(phi/TAU*(data.width-1))
		var y := roundi(theta/PI*(data.height-1))
		if data.surfaces[y*data.width+x] != 0: continue
		var p := Vector3(sin(theta)*cos(phi),cos(theta),sin(theta)*sin(phi))
		spawn_ground_model(cacti,p,i,rng.randf_range(0.55,1.25))

func rebuild(state: Dictionary, data: Dictionary, scenery: Array, render_config: Dictionary, spawn_actors: Callable) -> void:
	static_batch.reset()
	for child in get_children():
		remove_child(child)
		child.queue_free()
	resources.clear()
	bushes.clear()
	buildings.clear()
	sites.clear()
	placement_ghost=null
	ghost_kind=-1
	scenery_nodes.clear()
	scenery_scale=1.0
	var tree_sites := PackedVector3Array()
	if state.style == 1:
		for row in scenery:
			if row.kind in [3,4,5,6]: tree_sites.append(row.p)
		for row in state.resources:
			if row.kind == 1: tree_sites.append(row.p)
	terrain.rebuild(data,state.radius,state.style,tree_sites)
	if state.style == 1:
		terrain.plant_ferns(self,tree_sites,data,state.seed)
	residence=preload("res://residence.gd").new()
	residence.floor_blocks=data.home_floor
	var home_angle:=float(data.home_distance_m)/float(state.radius)
	var home_up:=Vector3(0,cos(home_angle),-sin(home_angle))
	residence.transform=Transform3D(Basis(Vector3.RIGHT,-home_angle),home_up*float(state.radius))
	add_child(residence)
	const roles=["","house","rock","tree","tree_alt","pine","dry_tree","table","chair","ship"]
	var palm_source: Node3D
	var palms: Array[Node] = []
	if state.style in [2,3]:
		palm_source = preload("res://art/palms/palms.glb").instantiate()
		palms = palm_source.find_children("*","MeshInstance3D",true,false)
	var cactus_source: Node3D
	var rock_source: Node3D
	var cacti: Array[Node] = []
	var sandstone: Array[Node] = []
	var snow_pines: Array[Node] = []
	var snow_rocks: Array[Node] = []
	var pine_source: Node3D
	if state.style == 4:
		pine_source = preload("res://art/snow_pine/pine.glb").instantiate()
		rock_source = preload("res://art/snow_rock/rock.glb").instantiate()
		snow_pines = pine_source.find_children("*","MeshInstance3D",true,false)
		snow_rocks = rock_source.find_children("*","MeshInstance3D",true,false)
	if state.style == 3:
		cactus_source = preload("res://art/cactus/cactus.glb").instantiate()
		rock_source = preload("res://art/sandstone/sandstone.glb").instantiate()
		cacti = cactus_source.find_children("*","MeshInstance3D",true,false)
		sandstone = rock_source.find_children("*","MeshInstance3D",true,false)
		plant_oasis_palms(palms,data,state.radius)
		plant_desert_cacti(cacti,data,state)
	for row in scenery:
		if row.kind in [10,11]:continue # 墙和围栏由住宅统一绘制
		var role: String = roles[row.kind]
		var prop: Node3D
		if state.style == 2 and row.kind in [3,4,5,6]:
			prop = spawn_ground_model(palms,row.p,scenery_nodes.size(),art.entries[role].height)
		elif state.style == 3 and row.kind in [3,4,5]:
			prop = spawn_ground_model(cacti,row.p,scenery_nodes.size(),1.15+0.22*(scenery_nodes.size()%4))
		elif state.style == 4 and row.kind in [2,3,4,5,6]:
			prop = spawn_ground_model(snow_rocks if row.kind == 2 else snow_pines,row.p,scenery_nodes.size(),art.entries[role].height)
		else:
			prop = spawn(role,row.p)
		scenery_nodes.append(prop)
		if row.kind==1: prop.rotate_object_local(Vector3.UP,PI)
	scenery_nodes=static_batch.build(self,scenery_nodes,render_config)
	# 保持角色位于静态景物与可采集资源之间的节点顺序。
	spawn_actors.call(state)
	var timber:String={3:"dry_tree",4:"pine"}.get(state.style,"tree_alt")
	for row in state.resources:
		if state.style == 2 and row.kind == 1:
			resources.append(spawn_ground_model(palms,row.p,resources.size(),art.entries[timber].height))
		elif state.style == 3 and row.kind != 1:
			resources.append(spawn_ground_model(sandstone,row.p,resources.size(),art.entries["rock"].height))
		elif state.style == 4:
			var wood: bool = row.kind == 1
			resources.append(spawn_ground_model(snow_pines if wood else snow_rocks,row.p,resources.size(),art.entries["pine" if wood else "rock"].height))
		else:
			resources.append(spawn(timber if row.kind==1 else "rock",row.p))
	if palm_source: palm_source.free()
	if cactus_source: cactus_source.free()
	if rock_source: rock_source.free()
	if pine_source: pine_source.free()
	for i in range(42 if state.style in [1,2] else 0):
		var p:=Vector3(sin(i*17.0)*.4,1,cos(i*12.0)*.4).normalized()
		spawn("flower",p)
	if state.style==2:
		var count:=0
		for y in range(12,data.height-12,5):
			for x in range(0,data.width-1,13):
				if count>=8 or data.surfaces[y*data.width+x]!=1:continue
				var theta:=PI*y/float(data.height-1)
				var phi:=TAU*x/float(data.width-1)
				var fish:=spawn("fish",Vector3(sin(theta)*cos(phi),cos(theta),sin(theta)*sin(phi)))
				fish.translate_object_local(Vector3.UP*.1)
				art.animate(fish,["swim","idle"],true)
				count+=1

func scale_landmarks(landmark_scale: float) -> void:
	if not is_equal_approx(scenery_scale,landmark_scale):
		for prop in scenery_nodes:prop.scale=Vector3.ONE*landmark_scale
		static_batch.set_scale(landmark_scale)
		scenery_scale=landmark_scale

func draw_objects(state: Dictionary, landmark_scale: float) -> void:
	while bushes.size()<state.bushes.size(): bushes.append(spawn("bush",state.bushes[bushes.size()].p))
	for i in bushes.size():
		bushes[i].visible=i<state.bushes.size()
		if bushes[i].visible:
			var wanted_scale:=Vector3.ONE*(.8 if state.bushes[i].ready>0 else 1.0)
			if bushes[i].scale!=wanted_scale:bushes[i].scale=wanted_scale
	for i in resources.size():
		var wanted_scale:=Vector3.ONE*(.92 if state.resources[i].ready>0 else 1.0)
		if resources[i].scale!=wanted_scale:resources[i].scale=wanted_scale
	var live:={}
	for row in state.buildings:
		live[row.id]=true
		if not buildings.has(row.id):
			buildings[row.id]=building_model(row.kind,state.style)
			add_child(buildings[row.id])
			pose(buildings[row.id],row.p,row.f)
		var building:Node3D=buildings[row.id]
		var building_scale:=Vector3.ONE*landmark_scale
		if building.scale!=building_scale:building.scale=building_scale
	for id in buildings.keys():
		if not live.has(id):
			buildings[id].queue_free()
			buildings.erase(id)
