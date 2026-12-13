extends Node3D
# 场景只显示游戏快照。球面碰撞、动物行为和建筑归属均由 C++ 决定。
const Terrain = preload("res://terrain.gd")
const Models = preload("res://models.gd")
const CombatFeedback = preload("res://combat_feedback.gd")
const WeaponSweep = preload("res://weapon_sweep.gd")
const JumpPreparation = preload("res://jump_preparation.gd")
const CombatDebug = preload("res://combat_debug.gd")
const AnimationBudget=preload("res://animation_budget.gd")
var animation_budget=AnimationBudget.new()
var combat_debug=CombatDebug.new()
var weapon_sweep := WeaponSweep.new()
var enemy_hits := preload("res://enemy_hits.gd").new()
var feedback := CombatFeedback.new()
var sweep_actor:Node3D
var humanoid_visuals:Dictionary={}
const WeaponChange=preload("res://weapon_change.gd")
var weapon_change:WeaponChange
const BowFootwork=preload("res://bow_footwork.gd")
var bow_feet:BowFootwork
const ActionPose=preload("res://action_pose.gd")
const BowVisual=preload("res://bow_visual.gd")
var bow_visual:=BowVisual.new()
var jump_prepare:JumpPreparation
var movement_visual:Dictionary={}
var terrain := Terrain.new()
var art := Models.new()
var surface := Node3D.new()
var stars := Node3D.new()
var actors: Array[Node3D] = []
var resources: Array[Node3D] = []
var bushes: Array[Node3D] = []
const FacilityVisual=preload("res://facility_visual.gd")
var buildings := {}
var placement_ghost:Node3D
var ghost_kind:=-1
var ghost_allowed:=false
var next_facility_refresh:=0
var scenery_nodes: Array[Node3D] = []
var residence: Node3D
var scenery_scale := 1.0
var static_batch=preload("res://batch_renderer.gd").new()
var arrow_pool=preload("res://object_pool.gd").new()
var render_config:Dictionary={}
var camera := Camera3D.new()
var bow_aim:=false
var aim_elevation:=0.0
var arrow_nodes:Dictionary={}
var sun := DirectionalLight3D.new()
var sky := Environment.new()
var weather_fx := preload("res://cloud_weather.gd").new()
var previous := Vector3.ZERO
var up_before := Vector3.UP
var heading := Vector3.FORWARD
var visual_facing := Vector3.FORWARD
var lock_target := -1
var lock_id := 0
var friendly_players:=PackedInt64Array()
var target_rows=preload("res://actor_frame.gd").new()
var pose_cache:Dictionary={}
var view_perf:Dictionary={}
var target_ring:=MeshInstance3D.new()
var lock_marker := Label3D.new()
var lock_range_m := 18.0
const VISUAL_TURN_RATE := (PI / 4.0) / 0.15
var yaw := 0.0
const HOME_DISTANCE:=9.928242
var camera_look_up_deg := 60.0
var pitch := atan2(4.4,8.9)
var distance := HOME_DISTANCE
var wanted := HOME_DISTANCE
var extent := 100.0
var star_nodes := {}
const STYLES := [Color.WHITE, Color("#98bd84"),Color("#79afd2"),Color("#d2aa78"),Color("#d6e2e9")]

func _ready() -> void:
	var lines:=PackedStringArray()
	for line in FileAccess.get_file_as_string("res://render_performance.yaml").split("\n"):
		if not line.strip_edges().begins_with("#"):lines.append(line)
	var settings:Variant=JSON.parse_string("\n".join(lines))
	if settings is Dictionary:render_config=settings
	arrow_pool.limit=clampi(int(render_config.get("pool_limit",64)),0,1024)
	feedback.effect_pool.limit=arrow_pool.limit
	movement_visual=JumpPreparation.load_config("res://movement_visual.yaml")
	lock_marker.text="◇"
	lock_marker.billboard=BaseMaterial3D.BILLBOARD_ENABLED
	lock_marker.font_size=44
	var ring:=TorusMesh.new()
	ring.inner_radius=0.45
	ring.outer_radius=0.50
	ring.rings=48
	ring.ring_segments=8
	var highlight:=StandardMaterial3D.new()
	highlight.shading_mode=BaseMaterial3D.SHADING_MODE_UNSHADED
	highlight.albedo_color=Color("#ffcf54")
	target_ring.mesh=ring
	target_ring.material_override=highlight
	target_ring.cast_shadow=GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	add_child(target_ring)
	target_ring.hide()
	add_child(lock_marker)
	lock_marker.hide()
	for node in [terrain,surface,stars,camera,sun,weather_fx,feedback,combat_debug,enemy_hits]: add_child(node)
	set_combat_debug(bool(feedback.config.get("debug_enabled",false)))
	camera.current = true
	camera.fov = 49
	sky.background_mode = Environment.BG_COLOR
	sky.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	sky.tonemap_mode = Environment.TONE_MAPPER_ACES
	sun.shadow_enabled = true
	sun.directional_shadow_max_distance = 48.0
	var environment := WorldEnvironment.new()
	environment.environment = sky
	add_child(environment)

func pose(node: Node3D,p: Vector3,f: Vector3=Vector3.ZERO,height: float=0) -> void:
	var up:=p.normalized()
	var front:=f.slide(up).normalized()
	if front.length_squared()<.001:
		front=up.cross(Vector3.RIGHT if absf(up.y)>.95 else Vector3.UP).normalized()
	node.transform=Transform3D(Basis(front.cross(up).normalized(),up,-front),terrain.surface_position(up,height))

func spawn(role: String,p: Vector3) -> Node3D:
	var node: Node3D=art.instantiate(role)
	surface.add_child(node)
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
		surface.add_child(placement_ghost)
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
	surface.add_child(root)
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

# 按稳定角色 ID 复用模型及动画缓存，NPC 或队友进出不打断其余角色。
func sync_roster(previous_rows:Array,rows:Array)->void:
	var indices:Dictionary={}
	for i in previous_rows.size():indices[previous_rows[i].id]=i
	var next_actors:Array[Node3D]=[]
	var visuals:Dictionary={}
	var poses:Dictionary={}
	lock_target=-1
	for i in rows.size():
		var row:Dictionary=rows[i]
		if row.id==lock_id:lock_target=i
		if indices.has(row.id):
			var old:int=indices[row.id]
			next_actors.append(actors[old])
			if humanoid_visuals.has(old):visuals[i]=humanoid_visuals[old]
			if pose_cache.has(old):poses[i]=pose_cache[old]
			indices.erase(row.id)
		else:
			var actor:=spawn(["player","rabbit","beast"][row.kind],row.p)
			next_actors.append(actor)
			if row.kind==0:visuals[i]=make_combat_visuals(actor,row.p)
	for old in indices.values():
		var actor:=actors[int(old)]
		if humanoid_visuals.has(old):humanoid_visuals[old].trail.reset()
		animation_budget.rows.erase(actor.get_instance_id())
		actor.hide()
		actor.queue_free()
	actors=next_actors
	humanoid_visuals=visuals
	pose_cache=poses
	if previous_rows[0].id!=rows[0].id:bind_local_visuals()

func bind_local_visuals()->void:
	# 保留玩家 UI 和既有测试引用；实际组件由角色表现容器持有。
	var local:Dictionary=humanoid_visuals[0]
	weapon_change=local.change
	jump_prepare=local.jump
	bow_feet=local.feet
	bow_visual=local.bow

func rebuild(state: Dictionary,data: Dictionary,scenery: Array,planets: Array,keep_camera:bool=false) -> void:
	# 雪原由偏冷的天空光补亮阴影；回到其他星球时恢复暖色日照。
	sky.ambient_light_color = Color("#e8effc") if state.style == 4 else Color("#fff5de")
	sun.light_color = Color("#fff1e3") if state.style == 4 else Color("#ffe4ab")
	if not keep_camera:
		lock_target=-1
		lock_marker.hide()
	feedback.reset()
	for node in arrow_nodes.values():
		if is_instance_valid(node):node.queue_free()
	arrow_nodes.clear()
	arrow_pool.clear()
	static_batch.reset()
	weapon_sweep.reset()
	combat_debug.reset()
	camera.h_offset=0.0
	camera.v_offset=0.0
	for parent in [surface,stars]:
		for node in parent.get_children():
			parent.remove_child(node)
			node.queue_free()
	enemy_hits.reset()
	actors.clear()
	pose_cache.clear()
	animation_budget.reset()
	resources.clear()
	bushes.clear()
	buildings.clear()
	placement_ghost=null
	ghost_kind=-1
	scenery_nodes.clear()
	scenery_scale=1.0
	star_nodes.clear()
	var tree_sites := PackedVector3Array()
	if state.style == 1:
		for row in scenery:
			if row.kind in [3,4,5,6]: tree_sites.append(row.p)
		for row in state.resources:
			if row.kind == 1: tree_sites.append(row.p)
	terrain.rebuild(data,state.radius,state.style,tree_sites)
	if state.style == 1:
		terrain.plant_ferns(surface,tree_sites,data,state.seed)
	residence=preload("res://residence.gd").new()
	residence.floor_blocks=data.home_floor
	var home_angle:=float(data.home_distance_m)/float(state.radius)
	var home_up:=Vector3(0,cos(home_angle),-sin(home_angle))
	residence.transform=Transform3D(Basis(Vector3.RIGHT,-home_angle),home_up*float(state.radius))
	surface.add_child(residence)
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
	scenery_nodes=static_batch.build(surface,scenery_nodes,render_config)
	for row in state.actors: actors.append(spawn(["player","rabbit","beast"][row.kind],row.p))
	for visual in humanoid_visuals.values():visual.trail.reset()
	humanoid_visuals.clear()
	for k in actors.size():
		if int(state.actors[k].kind)==0:
			humanoid_visuals[k]=make_combat_visuals(actors[k],Vector3(state.actors[k].p))
	bind_local_visuals()
	# 独立隐藏骨架用于固定步采样，不影响画面顿帧、插值或可见角色姿态。
	sweep_actor=spawn("player",state.actors[0].p)
	sweep_actor.hide()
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
	var center:=Vector3.ZERO
	for row in planets:
		if row.id==state.planet_id: center=row.position
	extent=state.radius
	for row in planets:
		if row.id==state.planet_id: continue
		var body:=MeshInstance3D.new()
		body.mesh=SphereMesh.new()
		var mat:=StandardMaterial3D.new()
		mat.shading_mode=BaseMaterial3D.SHADING_MODE_UNSHADED
		mat.albedo_color=STYLES[row.style]
		body.material_override=mat
		stars.add_child(body)
		body.position=(row.position-center)*5*maxf(1.0,state.radius/30.0)
		star_nodes[row.id]=body
		extent=maxf(extent,body.position.length()+state.radius)
	if not keep_camera:
		previous=state.actors[0].p
		up_before=previous
		heading=state.actors[0].f
		visual_facing=heading
		wanted=HOME_DISTANCE
		distance=HOME_DISTANCE
		yaw=0

func set_bow_aim(active:bool)->void:
	if active==bow_aim:return
	bow_aim=active
	aim_elevation=0

func create_arrow()->Node3D:
	var shaft:=MeshInstance3D.new()
	var mesh:=BoxMesh.new()
	mesh.size=Vector3(.035,.035,.68)
	var material:=StandardMaterial3D.new()
	material.albedo_color=Color("#e9c785")
	mesh.material=material
	shaft.mesh=mesh
	var feathers:=MeshInstance3D.new()
	var tail:=PrismMesh.new()
	tail.size=Vector3(.10,.08,.12)
	feathers.mesh=tail
	feathers.position.z=.28
	shaft.add_child(feathers)
	add_child(shaft)
	return shaft

func draw_arrows(rows:Array)->void:
	var live:Dictionary={}
	for row in rows:
		live[row.id]=true
		if not arrow_nodes.has(row.id):arrow_nodes[row.id]=arrow_pool.acquire(create_arrow)
		var node:Node3D=arrow_nodes[row.id]
		var direction:Vector3=row.direction
		node.position=Vector3(row.p)-direction*.34
		node.look_at(node.position+direction,Vector3.UP if absf(direction.y)<.95 else Vector3.RIGHT)
	for id in arrow_nodes.keys():
		if not live.has(id):
			arrow_pool.recycle(arrow_nodes[id])
			arrow_nodes.erase(id)

func handle_camera_input(event:InputEvent,captured:bool)->bool:
	if captured and event is InputEventMouseMotion:
		rotate_view(event.relative)
		return true
	if event is InputEventMouseButton and event.pressed:
		if event.button_index==MOUSE_BUTTON_WHEEL_UP:
			zoom(.82)
			return true
		if event.button_index==MOUSE_BUTTON_WHEEL_DOWN:
			zoom(1/.82)
			return true
	return false

func rotate_view(delta: Vector2) -> void:
	if bow_aim:
		yaw-=delta.x*.003
		aim_elevation=clampf(aim_elevation-delta.y*.003,-1.1,1.1)
		return
	yaw-=delta.x*.006
	pitch=clampf(pitch+delta.y*.005,-deg_to_rad(camera_look_up_deg) if distance<60 else .02,1.35)

func zoom(factor: float) -> void:
	if bow_aim:return
	wanted=clampf(wanted*factor,2.5,60000)

func overview() -> void:
	set_bow_aim(false)
	lock_target=-1
	wanted=clampf(extent*1.18/sin(deg_to_rad(camera.fov*.5)),2.5,60000)

func pick_star(pixel: Vector2) -> int:
	if distance<140: return 0
	var best:=0
	var depth:=INF
	for id in star_nodes:
		var node: Node3D=star_nodes[id]
		var pos:=node.global_position
		if camera.is_position_behind(pos): continue
		var ray:=(pos-camera.position).normalized()
		var closest:=camera.position+ray*clampf(-camera.position.dot(ray),0,camera.position.distance_to(pos))
		if closest.length()<terrain.radius: continue
		var hit_size:=maxf(9,camera.unproject_position(pos+camera.global_basis.x*node.scale.x*.5).distance_to(camera.unproject_position(pos)))
		var d:=camera.position.distance_to(pos)
		if d<depth and camera.unproject_position(pos).distance_to(pixel)<=hit_size:
			best=id
			depth=d
	return best

func camera_forward() -> Vector3:
	return heading.rotated(up_before,yaw).normalized()

func lock_facing() -> Vector3:
	if lock_target<0:return Vector3.ZERO
	var p:Vector3=target_rows.position_at(lock_target)
	return p.slide(up_before).normalized()

func can_lock(i:int) -> bool:
	return i>0 and target_rows.attackable_at(i) and actors[0].position.distance_to(actors[i].position)<=lock_range_m

func toggle_lock() -> void:
	if lock_target>=0:
		switch_target()
		return
	select_target()
	if lock_target<0:
		heading=visual_facing
		yaw=0

func select_target() -> void:
	var best:=INF
	var center:=get_viewport().get_visible_rect().get_center()
	var selected:=-1
	for i in range(1,target_rows.size()):
		var point:=actors[i].global_position
		if not can_lock(i) or not camera.is_position_in_frustum(point):continue
		var offset:=camera.unproject_position(point)-center
		var score:=offset.length_squared()
		if score<best:
			best=score
			selected=i
	if selected>=0:
		lock_target=selected
		lock_id=target_rows.id_at(selected)

# 使用镜头水平夹角，目标移出画面后仍能判断左右。
func target_bearing(i:int)->float:
	var offset:=actors[i].global_position-camera.global_position
	return atan2(offset.dot(camera.global_basis.x),offset.dot(camera_forward()))

func switch_target()->void:
	if lock_target<0 or lock_target>=target_rows.size():return
	var bearing:=target_bearing(lock_target)
	var side:=0.0 if absf(bearing)<deg_to_rad(1.0) else -signf(bearing)
	var best_rank:=3
	var best_distance:=INF
	var selected:=-1
	for i in range(1,target_rows.size()):
		if i==lock_target or not can_lock(i):continue
		var delta:=wrapf(target_bearing(i)-bearing,-PI,PI)
		var rank:=0
		if side!=0:
			if is_zero_approx(delta):rank=2
			elif delta*side<0:rank=1
		var gap:=actors[0].position.distance_squared_to(actors[i].position)
		if rank<best_rank or (rank==best_rank and gap<best_distance):
			best_rank=rank
			best_distance=gap
			selected=i
	if selected>=0:
		lock_target=selected
		lock_id=target_rows.id_at(selected)
		lock_marker.position=actors[selected].position+target_rows.position_at(selected)*0.95

func set_combat_debug(enabled:bool)->void:
	combat_debug.set_enabled(enabled)
	weapon_sweep.set_debug(enabled,int(feedback.config.get("debug_sample_limit",128)))

func make_combat_visuals(actor:Node3D,p:Vector3)->Dictionary:
	var result:Dictionary={"previous":p,"id":0,"bow":BowVisual.new(),"aim_pose":null,"change":null,"feet":null,"jump":null,"trail":WeaponSweep.new()}
	var skeleton:Skeleton3D=actor.get_meta("weapon_skeleton",null) as Skeleton3D
	var animator:AnimationPlayer=actor.get_meta("clips",null) as AnimationPlayer
	if skeleton==null:return result
	var aim_pose:=ActionPose.new()
	aim_pose.actor=actor
	skeleton.add_child(aim_pose)
	result.aim_pose=aim_pose
	var change:=WeaponChange.new()
	if change.configure(skeleton,animator):
		skeleton.add_child(change)
		result.change=change
	else:change.free()
	if animator!=null:
		var feet:=BowFootwork.new()
		feet.configure(skeleton,animator)
		skeleton.add_child(feet)
		result.feet=feet
		if not movement_visual.is_empty():
			var jump:=JumpPreparation.new()
			if jump.configure(skeleton,animator,movement_visual):
				skeleton.add_child(jump)
				result.jump=jump
			else:jump.free()
	return result

# 所有同型人形共享同步隐藏采样器。每次按权威世界原点、朝向与相位重新取样，
# 不从可见骨架、相机、帧率、LOD 或上一次攻击者的姿态推断命中。
func sample_combat_pose(q:Dictionary)->PackedVector3Array:
	if not is_instance_valid(sweep_actor) or int(q.kind)!=0:return PackedVector3Array()
	var origin:Vector3=q.origin
	var up:=origin.normalized()
	var front:Vector3=Vector3(q.forward).slide(up).normalized()
	if front.length_squared()<.5:return PackedVector3Array()
	sweep_actor.global_transform=Transform3D(Basis(front.cross(up).normalized(),up,-front),origin)
	if int(q.gear)==0xffffffff:
		art.set_equipment(sweep_actor,[])
		if not art.animate(sweep_actor,[str(q.animation)],false,float(q.phase)):return PackedVector3Array()
		ActionPose.apply_offset(sweep_actor,q.action_direction,int(q.socket))
		var skeleton:Skeleton3D=sweep_actor.get_meta("weapon_skeleton")
		var hands:Array=sweep_actor.get_meta("attack_hands")
		if hands[0]<0 or hands[1]<0:return PackedVector3Array()
		var wrist:=skeleton.to_global(skeleton.get_bone_global_pose(hands[0]).origin)
		if int(q.socket)==1:
			wrist=wrist.lerp(skeleton.to_global(skeleton.get_bone_global_pose(hands[1]).origin),0.5)
		var basis:=sweep_actor.global_basis
		return PackedVector3Array([wrist,basis.x,basis.y,basis.z])
	art.set_equipment(sweep_actor,[str(q.visual)])
	var found:bool=false
	for part in sweep_actor.get_meta("gear_parts",[]):
		if part[0]!=str(q.visual) or not part[1].visible:continue
		found=(int(q.socket)==0 and part[1].get_parent()==sweep_actor.get_meta("weapon_mount",null)) or (int(q.socket)==1 and part[1].has_meta("off_hand_bone")) or (int(q.socket)==2 and part[2]=="bow" and part[1].has_meta("bow_bone"))
		if found:break
	if not found:return PackedVector3Array()
	if not art.animate(sweep_actor,[str(q.animation)],false,float(q.phase)):return PackedVector3Array()
	ActionPose.apply_offset(sweep_actor,q.action_direction,int(q.socket))
	var transform:Transform3D=weapon_sweep.socket_transform(sweep_actor,int(q.socket),str(q.visual))
	if absf(transform.basis.determinant())<.000001:return PackedVector3Array()
	if int(q.socket)==2 and not Vector3(q.action_direction).is_zero_approx():
		transform.basis=BowVisual.aim_basis(q.action_direction,up,front)
	if not str(q.blade).is_empty():weapon_sweep.record_pose(q,transform,feedback.config)
	return PackedVector3Array([transform.origin,transform.basis.x,transform.basis.y,transform.basis.z])

func apply_combat_geometry(geometry:Dictionary)->void:
	feedback.apply_geometry(geometry)
	weapon_sweep.clear_debug()

# 根据闪避请求的切向与角色自身朝向选择动画，不根据碰撞后的实际位移选择。
static func step_dodge_clip(direction:Vector3,forward:Vector3,up:Vector3)->String:
	var front:Vector3=forward.slide(up).normalized()
	var travel:Vector3=direction.slide(up).normalized()
	var right:Vector3=front.cross(up).normalized()
	var lateral:float=travel.dot(right)
	var longitudinal:float=travel.dot(front)
	if absf(lateral)>absf(longitudinal):
		return "dodge_right" if lateral>0 else "dodge_left"
	return "dodge_backward" if longitudinal<0 else "dodge_forward"

func draw_combat_actor(actor:Node3D,actor_id:int,p:Vector3,f:Vector3,facing:Vector3,state:Dictionary,visual:Dictionary,dt:float,radius:float,aiming:bool)->void:
	if int(visual.id)!=actor_id:
		visual.id=actor_id;visual.previous=p;visual.trail.reset()
	var prior:Vector3=visual.previous
	var moving:bool=prior.distance_squared_to(p)>1e-10
	var reversing:bool=(p-prior).dot(f)<0
	if state.has("walk_direction"):
		moving=state.walk_direction!=0
		reversing=state.walk_direction<0
	var up:Vector3=p.normalized()
	var render_facing:Vector3=f if int(state.attack.stage)>0 or int(state.stance)==3 else facing
	var jump_modifier:JumpPreparation=visual.jump
	var feet_modifier:BowFootwork=visual.feet
	var change_modifier:WeaponChange=visual.change
	var bow_modifier=visual.bow
	if state.stance==4:
		# 临时朝翻滚方向播放，末段平滑回到原逻辑朝向；摄像机和业务朝向均不改变。
		var direction:Vector3=Vector3(state.attack.get("evade_direction",Vector3.ZERO)).slide(up).normalized()
		if direction.length_squared()>.5:
			var roll_phase:float=float(state.dodge_phase)
			var turn_in:float=float(movement_visual.get("roll_turn_in_phase",.15))
			var turn_out:float=float(movement_visual.get("roll_turn_out_phase",.65))
			var weight:float=smoothstep(0.0,turn_in,roll_phase)*(1.0-smoothstep(turn_out,1.0,roll_phase))
			render_facing=facing.rotated(up,facing.signed_angle_to(direction,up)*weight)
	pose(actor,p,render_facing,state.height)
	actor.global_position=Vector3(state.world_origin) # 与隐藏采样器一致的地面原点
	var clips:Array=["idle_loop"]
	var phase:float=-1.0
	if state.stance==4:
		clips=["roll"]
		phase=state.dodge_phase
	elif state.stance==5:
		# 四向专用原地动画，逻辑朝向保持不变。碰撞阻挡也不改变动画方向。
		var evade:Vector3=state.attack.get("evade_direction",Vector3.ZERO)
		clips=[step_dodge_clip(evade,Vector3(f),up)]
		phase=state.dodge_phase
	elif bool(state.attack.projectile) and int(state.attack.stage) in [5,6]:
		clips=[str(state.attack.animation)]
		phase=float(state.attack.pose_phase)
	elif bool(state.attack.projectile) and int(state.attack.stage) in [2,3,4]:
		clips=[str(state.attack.animation)]
		phase=float(state.attack.pose_phase)
	elif aiming:
		clips=[str(state.aim_animation)]
	elif int(state.attack.stage)==1:
		# 自动接敌时只使用行走/待机动作，不预摆挥剑姿势。
		clips=["walk_loop"] if moving else ["idle_loop"]
	elif int(state.attack.stage) in [5,6]:
		# 使用实际攻击动画的前摇部分逐步准备，释放从同一采样进度继续。
		clips=feedback.attack_clips(state.attack)
		phase=float(state.attack.pose_phase)
	elif int(state.attack.stage) in [2,3,4]:
		clips=feedback.attack_clips(state.attack)
		# 前摇结束对应配置的动画接触帧，而非所有武器强制使用同一归一化进度。
		phase=float(state.attack.pose_phase) # 实际战斗阶段不被表现顿帧覆盖
	elif feedback.reaction(actor_id)>0 and state.stance!=3:
		clips=["hit_chest"] # 若模型没有此动作，仍有程序化倾斜反馈
		phase=1.0-feedback.reaction(actor_id)
	elif state.height>0: clips=["jump_loop"]
	elif state.stance==3:
		clips=[str(state.guard_animation)]
		phase=float(state.guard_phase) # 可见盾牌与碰撞姿态一致
	elif state.stance==2: clips=["crouch_fwd_loop"] if moving else ["crouch_idle_loop"]
	elif moving: clips=["sprint_loop"] if state.stance==1 else ["walk_loop"]
	var backwards:bool=clips[0] in ["walk_loop","crouch_fwd_loop"] and reversing
	# 闪避取消必须即时显示，旧受击顿帧不能覆盖新动作。
	if state.dodge_phase<0 and int(state.attack.stage)==0 and int(state.stance)!=3 and feedback.is_frozen(actor_id) and not feedback.is_outgoing_frozen(actor_id):
		feedback.pause_animation(actor)
	else:
		if not art.animate(actor,clips,phase<0,phase,backwards) and (int(state.attack.stage)>=2 or state.stance in [3,5] or aiming):
			push_error("可见动作动画缺失："+str(clips))
	var aim_direction:Vector3=state.action_direction
	if visual.aim_pose!=null:
		visual.aim_pose.direction=aim_direction
		visual.aim_pose.attack_socket=int(state.attack.socket) if int(state.attack.stage)>0 else -1
	# 保留行走/冲刺动画循环，仅叠加由蓄力进度驱动的准备姿态。
	if is_instance_valid(jump_modifier):
		var charge:float=float(state.attack.get("jump_charge_phase",0.0))
		var allowed:bool=state.height<=0 and int(state.attack.stage)==0 and int(state.stance) in [0,1] and feedback.reaction(actor_id)<=0
		jump_modifier.set_charge(charge if allowed else 0.0,moving,dt,not allowed)
	if is_instance_valid(feet_modifier):
		var stride:float=prior.distance_to(p)*radius
		if Vector3(p-prior).dot(f)<0:stride=-stride
		feet_modifier.advance_step(stride,moving and (aiming or (bool(state.attack.projectile) and int(state.attack.stage) in [2,3,4,5,6])))
	if is_instance_valid(change_modifier):change_modifier.set_phase(float(state.quickbar.phase),str(state.switch_animation))
	actor.scale.y=1.0
	art.set_equipment(actor,state.equipment_visuals)
	if (bool(state.get("primary_binding",{}).get("info",{}).get("projectile",false)) or bool(state.get("secondary_binding",{}).get("info",{}).get("projectile",false))) and actor.has_meta("bow_mount"):
		bow_modifier.configure(actor)
		var drawing:bool=bool(state.attack.projectile) and state.attack.stage in [5,6]
		bow_modifier.update(aim_direction if aiming or bool(state.attack.projectile) else Vector3.ZERO,up,f,state.attack.attack_charge_phase,drawing)
	# 人形受击动作不可用时，程序化轻微倾斜仍然可见。
	if state.dodge_phase<0 and int(state.attack.stage)==0 and state.stance!=3:feedback.apply_reaction(actor,actor_id)
	visual.trail.update_trail(self,actor,state.attack,dt,feedback.config,distance<60 and camera.is_position_in_frustum(actor.global_position))
	visual.previous=p

func draw_state(state: Dictionary,dt: float=0.02,impacts:Array=[]) -> void:
	var view_start:int=Time.get_ticks_usec()
	animation_budget.begin()
	feedback.advance(dt)
	feedback.consume(impacts,terrain,state.actors[0].p,state.radius,int(state.actors[0].id))
	target_rows.read(state)
	var player: Dictionary=state.actors[0]
	weapon_sweep.debug_actor_id=int(player.id)
	var moving: bool=previous.distance_squared_to(player.p)>1e-10
	var up:Vector3=player.p.normalized()
	var transport:=Quaternion(up_before,up)
	heading=(transport*heading).slide(up).normalized()
	# 先跟随球面切平面，再沿最短角转向；中途换向从当前显示姿态继续。
	visual_facing=(transport*visual_facing).slide(up).normalized()
	var angle:=visual_facing.signed_angle_to(player.f,up)
	# 前摇已经逐步转身，模型直接跟随，确保落刀方向和命中判定一致。
	if state.swing>0 or state.dodge_phase>=0 or int(state.attack.stage) in [1,5,6]:
		# 闪避方向立即跟随权威位姿，不等待普通转向插值。
		visual_facing=player.f
	else:
		visual_facing=visual_facing.rotated(up,move_toward(0.0,angle,VISUAL_TURN_RATE*dt))
	up_before=up
	distance=exp(lerpf(log(distance),log(wanted),1-exp(-9*dt)))
	# 大星球要先离开地表再向星心取景；远景适当放大地标，近景仍用真实尺寸。
	var orbit_scale:=maxf(1.0,state.radius/30.0)
	var focus:=smoothstep(35*orbit_scale,125*orbit_scale,distance)
	var landmark_scale:=lerpf(1.0,minf(orbit_scale,5.0),focus)
	if not is_equal_approx(scenery_scale,landmark_scale):
		for prop in scenery_nodes:prop.scale=Vector3.ONE*landmark_scale
		static_batch.set_scale(landmark_scale)
		scenery_scale=landmark_scale
	var actor_start:int=Time.get_ticks_usec()
	for i in range(actors.size()):
		var actor:=actors[i]
		var actor_id:int=target_rows.id_at(i)
		if i==0:
			var combat:Dictionary=state.combat_actors[actor_id]
			# 玩家也用公共帧；UI 调试仍读取独立的详细玩家快照。
			draw_combat_actor(actor,actor_id,player.p,player.f,visual_facing,combat,humanoid_visuals[0],dt,float(state.radius),bool(combat.bow_aim))
		elif state.get("combat_actors",{}).has(actor_id) and target_rows.mode_at(i)!=6:
			var combat:Dictionary=state.combat_actors[actor_id]
			var p:Vector3=target_rows.position_at(i)
			var f:Vector3=target_rows.forward_at(i)
			if not humanoid_visuals.has(i):humanoid_visuals[i]=make_combat_visuals(actor,p)
			draw_combat_actor(actor,actor_id,p,f,f,combat,humanoid_visuals[i],dt,float(state.radius),bool(combat.bow_aim))
		else:
			var p:Vector3=target_rows.position_at(i)
			var f:Vector3=target_rows.forward_at(i)
			var mode:int=target_rows.mode_at(i)
			var dead:bool=mode==6 and target_rows.hp_at(i)<=0
			var frozen:bool=dead or feedback.is_frozen(actor_id)
			var reaction:float=feedback.reaction(actor_id)
			var important:bool=mode!=0 or (lock_target>=0 and actor_id==lock_id) or reaction>0 or frozen
			var desired_scale:=Vector3(1,.85 if mode==1 else 1.0,1)*landmark_scale
			var old:Dictionary=pose_cache.get(i,{})
			# 仅平静且未变换的 NPC 可跳过根节点写入；受击/死亡必须恢复原始姿态。
			if not bool(render_config.get("incremental_pose",true)) or important or bool(old.get("important",true)) or old.get("id",0)!=actor_id or old.get("p",Vector3.ZERO)!=p or old.get("f",Vector3.ZERO)!=f or old.get("scale",Vector3.ZERO)!=desired_scale:
				pose(actor,p,f)
				if target_rows.kind_at(i)!=0:actor.position=terrain.wildlife_foot(p.normalized())
				actor.scale=desired_scale
				pose_cache[i]={"id":actor_id,"p":p,"f":f,"scale":desired_scale,"important":important}
			var walk_left:float=0.18 if old.get("p",p)!=p else maxf(0.0,float(old.get("walk_left",0.0))-dt)
			pose_cache[i]["walk_left"]=walk_left
			animation_budget.update(actor,actor_id,-1 if mode==0 and walk_left>0 else mode,camera,art,dt,important,frozen)
			if dead:
				var fall:float=feedback.death_progress(actor_id)
				actor.rotate_object_local(Vector3.FORWARD,PI*.5*fall)
				actor.position+=p*.25*fall
			elif not frozen:
				feedback.apply_reaction(actor,actor_id)
	var actor_ms:float=float(Time.get_ticks_usec()-actor_start)/1000.0
	# 拖尾仅使用可见武器挂点的实际世界轨迹，随攻击结束自然消散。
	# F9 采样来自实际公共挂点回调，绿色接触来自权威命中事件。
	for impact in impacts:
		if int(impact.attacker_id)==weapon_sweep.debug_actor_id and (int(impact.flags)&32)!=0 and weapon_sweep.debug_enabled:
			weapon_sweep.debug_contacts.append(Vector3(impact.contact_world))
			if weapon_sweep.debug_contacts.size()>weapon_sweep.debug_sample_limit:weapon_sweep.debug_contacts.pop_front()
	if combat_debug.enabled:
		combat_debug.draw(state,terrain,weapon_sweep,feedback.config,actors,distance<60)
	previous=player.p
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
			surface.add_child(buildings[row.id])
			pose(buildings[row.id],row.p,row.f)
		var building:Node3D=buildings[row.id]
		var building_scale:=Vector3.ONE*landmark_scale
		if building.scale!=building_scale:building.scale=building_scale
	for id in buildings.keys():
		if not live.has(id):
			buildings[id].queue_free()
			buildings.erase(id)
	var target:Vector3=(actors[0].position+up*(.6 if state.stance==2 else 1.0))*(1-focus)
	if lock_target>=0 and (lock_target>=target_rows.size() or target_rows.id_at(lock_target)!=lock_id or not can_lock(lock_target) or distance>=60):
		lock_target=-1
		lock_id=0
	var marked:int=lock_target
	if marked<0 and int(state.attack.stage)>0:
		var selected:int=state.attack.get("debug",{}).get("target_id",0)
		if selected!=0:
			for i in range(1,target_rows.size()):
				if target_rows.id_at(i)==selected and target_rows.hp_at(i)>0:
					marked=i
					break
	target_ring.visible=marked>=0 and distance<60
	if target_ring.visible:
		var normal:Vector3=target_rows.position_at(marked).normalized()
		var foot:Vector3=terrain.wildlife_foot(normal)
		var tangent:Vector3=target_rows.forward_at(marked).normalized()
		var across:=tangent.cross(normal)
		var slope_x:Vector3=terrain.wildlife_foot((foot+across*0.4).normalized())-foot
		var slope_z:Vector3=terrain.wildlife_foot((foot+tangent*0.4).normalized())-foot
		var ground_up:=slope_x.cross(slope_z).normalized()
		target_ring.transform=Transform3D(Basis(Quaternion(Vector3.UP,ground_up)),foot+ground_up*0.06)
	lock_marker.visible=lock_target>=0
	if lock_target>=0:
		lock_marker.position=actors[lock_target].position+target_rows.position_at(lock_target)*0.95
	var front:=heading.rotated(up,yaw)
	# 平视后只旋转视线，避免相机沿轨道钻入地下。
	pitch=maxf(pitch,-deg_to_rad(camera_look_up_deg))
	var orbit_pitch:=maxf(pitch,.02)
	camera.position=target+distance*(up*sin(orbit_pitch)-front*cos(orbit_pitch))
	camera.far=distance+extent*2+250
	camera.near=maxf(.05,distance*.0001)
	if bow_aim:
		var side:=front.cross(up).normalized()
		camera.position=actors[0].position+up*1.6+side*.55-front*2.1
		var sight:=front
		sight=sight.rotated(sight.cross(up).normalized(),aim_elevation)
		camera.look_at(camera.position+sight,up)
	elif pitch<.02 and distance<60:
		camera.look_at(camera.position+front*cos(pitch)-up*sin(pitch),up)
	else:
		camera.look_at(target,up)
	enemy_hits.refresh(target_rows,actors,camera,impacts,dt)
	residence.cutaway(actors[0].global_position,camera.global_position)
	draw_arrows(state.arrows)
	# 震动只修改相机显示偏移，不写回瞄准方向、角色位置或世界时间。
	var shake:Vector2=feedback.camera_offset() if distance<60 else Vector2.ZERO
	camera.h_offset=shake.x
	camera.v_offset=shake.y
	for node in star_nodes.values():
		var diameter:=maxf(state.radius*2,camera.position.distance_to(node.position)*.004)
		node.scale=Vector3.ONE*diameter
	var daylight:=(.72 if state.weather!=0 else 1.0)*(.2+.8*maxf(0,sin((state.day-.25)*TAU)))
	# 环境光只负责补亮背光面，给正午直射下的雪地和人物保留色差。
	sky.ambient_light_energy = lerpf(0.36, 0.40, daylight) if state.style == 4 else lerpf(0.22, 0.42, daylight)
	sun.light_energy = lerpf(0.12, 0.72, daylight)
	sun.position=up*35-front*20-front.cross(up)*15
	sun.look_at(Vector3.ZERO,up)
	# 在与网页相同的线性色域中混合昼夜天空，沙尘和落雪各有自己的天色。
	var sky_color:=Color("#20304c").srgb_to_linear().lerp(Color("#a8d5ce").srgb_to_linear(),daylight)
	if state.weather==2: sky_color=sky_color.lerp(Color("#d3bb92").srgb_to_linear(),.45)
	if state.weather==3: sky_color=sky_color.lerp(Color("#e2eaf1").srgb_to_linear(),.35)
	sky.background_color=sky_color.lerp(Color("#10182c").srgb_to_linear(),focus).linear_to_srgb()
	sky.fog_enabled=state.weather in [4,5] and focus<.2
	sky.fog_density=.012
	weather_fx.draw_weather(state,terrain,camera)
	static_batch.update_shadows(camera.global_position)
	view_perf={"view_ms":float(Time.get_ticks_usec()-view_start)/1000.0,"actors_ms":actor_ms,"batches":static_batch.batches.size(),"instances":static_batch.instance_count,"arrow_pool":arrow_pool.free_nodes.size(),"effect_pool":feedback.effect_pool.free_nodes.size()}
