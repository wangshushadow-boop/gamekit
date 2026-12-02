extends Node3D
# 场景只显示游戏快照。球面碰撞、动物行为和建筑归属均由 C++ 决定。
const Terrain = preload("res://terrain.gd")
const Models = preload("res://models.gd")
var terrain := Terrain.new()
var art := Models.new()
var surface := Node3D.new()
var stars := Node3D.new()
var actors: Array[Node3D] = []
var resources: Array[Node3D] = []
var bushes: Array[Node3D] = []
var buildings := {}
var camera := Camera3D.new()
var sun := DirectionalLight3D.new()
var sky := Environment.new()
var weather_fx := CPUParticles3D.new()
var previous := Vector3.ZERO
var up_before := Vector3.UP
var heading := Vector3.FORWARD
var yaw := 0.0
const HOME_DISTANCE:=9.928242
var pitch := atan2(4.4,8.9)
var distance := HOME_DISTANCE
var wanted := HOME_DISTANCE
var extent := 100.0
var star_nodes := {}
const STYLES := [Color.WHITE, Color("#98bd84"),Color("#79afd2"),Color("#d2aa78"),Color("#d6e2e9")]

func _ready() -> void:
	for node in [terrain,surface,stars,camera,sun,weather_fx]: add_child(node)
	camera.current = true
	camera.fov = 49
	sky.background_mode = Environment.BG_COLOR
	sky.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	sky.ambient_light_color = Color("#fff5de")
	sky.tonemap_mode = Environment.TONE_MAPPER_ACES
	sun.light_color = Color("#ffe4ab")
	var environment := WorldEnvironment.new()
	environment.environment = sky
	add_child(environment)
	var drop := SphereMesh.new()
	drop.radius=.04
	drop.height=.08
	weather_fx.mesh=drop
	weather_fx.amount=90
	weather_fx.lifetime=1.4
	weather_fx.emission_shape=CPUParticles3D.EMISSION_SHAPE_BOX
	weather_fx.emission_box_extents=Vector3(5,.2,5)
	weather_fx.local_coords=true
	weather_fx.emitting=false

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
	return node

func rebuild(state: Dictionary,data: Dictionary,scenery: Array,planets: Array) -> void:
	for parent in [surface,stars]:
		for node in parent.get_children():
			parent.remove_child(node)
			node.queue_free()
	actors.clear()
	resources.clear()
	bushes.clear()
	buildings.clear()
	star_nodes.clear()
	terrain.rebuild(data,state.radius,state.style)
	const roles=["","house","rock","tree","tree_alt","pine","dry_tree","table","chair","ship"]
	for row in scenery:
		var prop:=spawn(roles[row.kind],row.p)
		if row.kind==1: prop.rotate_object_local(Vector3.UP,PI)
	for row in state.actors: actors.append(spawn(["player","rabbit","beast"][row.kind],row.p))
	var timber:String={3:"dry_tree",4:"pine"}.get(state.style,"tree_alt")
	for row in state.resources: resources.append(spawn(timber if row.kind==1 else "rock",row.p))
	for i in range(42):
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
		body.position=(row.position-center)*5
		star_nodes[row.id]=body
		extent=maxf(extent,body.position.length()+state.radius)
	previous=state.actors[0].p
	up_before=previous
	heading=state.actors[0].f
	wanted=HOME_DISTANCE
	distance=HOME_DISTANCE
	yaw=0

func rotate_view(delta: Vector2) -> void:
	yaw-=delta.x*.006
	pitch=clampf(pitch+delta.y*.005,.02,1.35)

func zoom(factor: float) -> void:
	wanted=clampf(wanted*factor,2.5,60000)

func overview() -> void:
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

func draw_state(state: Dictionary,dt: float=0.02) -> void:
	var player: Dictionary=state.actors[0]
	var moving: bool=previous.distance_squared_to(player.p)>1e-10
	for i in range(actors.size()):
		var row: Dictionary=state.actors[i]
		pose(actors[i],row.p,row.f,state.height if i==0 else 0.0)
		var actor:=actors[i]
		if i==0:
			var clips:Array=["idle_loop"]
			var phase:float=-1.0
			if state.stance==4:
				clips=["roll"]
				phase=state.dodge_phase
			elif state.swing>0:
				clips=["pistol_shoot"] if int(state.equipment_mask)&16 else (["treechopping_loop"] if int(state.equipment_mask)&11 else ["sword_regular_a"])
				phase=1.0-state.swing/state.swing_duration
			elif state.height>0: clips=["jump_loop"]
			elif state.stance==3: clips=["sword_block"]
			elif state.stance==2: clips=["crouch_fwd_loop"] if moving else ["crouch_idle_loop"]
			elif moving: clips=["sprint_loop"] if state.stance==1 else ["walk_loop"]
			var backwards:bool=clips[0] in ["walk_loop","crouch_fwd_loop"] and (player.p-previous).dot(player.f)<0
			art.animate(actor,clips,phase<0,phase,backwards)
			actor.scale.y=1.0
			art.set_equipment(actor,int(state.equipment_mask))
		else:
			art.animate(actor,["run","walk"] if row.mode in [2,5] else ["idle","stand"],true)
			actor.scale.y=.7 if row.mode in [1,6] else 1.0
	previous=player.p
	while bushes.size()<state.bushes.size(): bushes.append(spawn("bush",state.bushes[bushes.size()].p))
	for i in bushes.size():
		bushes[i].visible=i<state.bushes.size()
		if bushes[i].visible: bushes[i].scale=Vector3.ONE*(.8 if state.bushes[i].ready>0 else 1.0)
	for i in resources.size(): resources[i].scale=Vector3.ONE*(.92 if state.resources[i].ready>0 else 1.0)
	var live:={}
	for row in state.buildings:
		live[row.id]=true
		if not buildings.has(row.id):
			var role:="bench" if row.kind==1 else ("cabin" if state.style==2 else "house")
			buildings[row.id]=spawn(role,row.p)
		pose(buildings[row.id],row.p,row.f)
	for id in buildings.keys():
		if not live.has(id):
			buildings[id].queue_free()
			buildings.erase(id)
	var up:Vector3=player.p
	heading=(Quaternion(up_before,up)*heading).slide(up).normalized()
	up_before=up
	distance=exp(lerpf(log(distance),log(wanted),1-exp(-9*dt)))
	var focus:=smoothstep(35,125,distance)
	var target:Vector3=(actors[0].position+up*(.6 if state.stance==2 else 1.0))*(1-focus)
	var front:=heading.rotated(up,yaw)
	camera.position=target+distance*(up*sin(pitch)-front*cos(pitch))
	camera.far=distance+extent*2+250
	camera.near=maxf(.05,distance*.0001)
	camera.look_at(target,up)
	for node in star_nodes.values():
		var diameter:=maxf(state.radius*2,camera.position.distance_to(node.position)*.004)
		node.scale=Vector3.ONE*diameter
	surface.visible=distance<180
	var daylight:=(.72 if state.weather!=0 else 1.0)*(.2+.8*maxf(0,sin((state.day-.25)*TAU)))
	# 环境光只负责补亮背光面，给正午直射下的雪地和人物保留色差。
	sky.ambient_light_energy = lerpf(0.22, 0.42, daylight)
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
	weather_fx.transform=actors[0].transform
	weather_fx.translate_object_local(Vector3.UP*3)
	weather_fx.gravity=Vector3(1,-8,0)
	weather_fx.color=Color.WHEAT if state.weather==2 else Color.WHITE if state.weather==3 else Color.LIGHT_BLUE
	weather_fx.emitting=state.weather in [1,2,3,5] and distance<60
