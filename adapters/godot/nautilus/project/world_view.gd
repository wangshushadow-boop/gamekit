extends Node3D
# 所有模型都是快照的投影，不创建第二套物理或游戏状态。
const TerrainView = preload("res://terrain.gd")
var terrain = TerrainView.new()
var fixed_nodes := Node3D.new()
var moving_nodes := Node3D.new()
var actors: Array[Node3D] = []
var resources: Array[Node3D] = []
var bushes: Array[Node3D] = []
var buildings := {}
var camera := Camera3D.new()
var sun := DirectionalLight3D.new()

func _ready() -> void:
	add_child(terrain)
	add_child(fixed_nodes)
	add_child(moving_nodes)
	add_child(camera)
	camera.current = true
	camera.far = 220.0
	add_child(sun)
	sun.rotation_degrees = Vector3(-50,-35,0)
	var env := Environment.new()
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color("#b9c9de")
	env.ambient_light_energy = 0.8
	var world_env := WorldEnvironment.new()
	world_env.environment = env
	add_child(world_env)

func shape(parent: Node3D, mesh: Mesh, color: Color, pos: Vector3) -> MeshInstance3D:
	var node := MeshInstance3D.new()
	node.mesh = mesh
	var mat := StandardMaterial3D.new()
	mat.albedo_color = color
	node.material_override = mat
	parent.add_child(node)
	node.position = pos
	return node

func box(parent: Node3D, size: Vector3, color: Color, pos: Vector3) -> void:
	var mesh := BoxMesh.new()
	mesh.size = size
	shape(parent,mesh,color,pos)

func ball(parent: Node3D, r: float, color: Color, pos: Vector3) -> void:
	var mesh := SphereMesh.new()
	mesh.radius = r
	mesh.height = r*2
	shape(parent,mesh,color,pos)

func anchor(parent: Node3D) -> Node3D:
	var node := Node3D.new()
	parent.add_child(node)
	return node

func pose(node: Node3D, p: Vector3, f: Vector3 = Vector3.ZERO, height: float = 0.0) -> void:
	# Y 轴为星球径向，-Z 轴为角色前方。
	var up := p.normalized()
	var forward := (f-up*f.dot(up)).normalized()
	if forward.length_squared() < 0.001:
		forward = up.cross(Vector3.RIGHT if absf(up.y)>0.95 else Vector3.UP).normalized()
	node.transform = Transform3D(Basis(forward.cross(up).normalized(),up,-forward),terrain.surface_position(up,height))

func obstacle(parent: Node3D, kind: int, r: float) -> Node3D:
	var n := anchor(parent)
	match kind:
		2:
			ball(n,r,Color("#92948b"),Vector3(0,r*0.65,0))
		3,4,5,6:
			box(n,Vector3(r*2,1.6,r*2),Color("#765237"),Vector3(0,0.8,0))
			ball(n,0.95,Color("#51875b"),Vector3(0,2.1,0))
		_:
			box(n,Vector3(r*1.4,1.2 if kind==1 else 0.65,r*1.4),Color("#ac855d"),Vector3(0,0.6,0))
	return n

func rebuild(state: Dictionary, data: Dictionary, scenery: Array) -> void:
	for parent in [fixed_nodes,moving_nodes]:
		for child in parent.get_children():
			parent.remove_child(child)
			child.queue_free()
	actors.clear()
	resources.clear()
	bushes.clear()
	buildings.clear()
	terrain.rebuild(data,state.radius,state.style)
	for row in scenery:
		var n := obstacle(fixed_nodes,row.kind,row.radius)
		pose(n,row.p)
	for row in state.actors:
		var n := anchor(moving_nodes)
		var color := Color("#e7c09b") if row.kind==0 else Color("#d4d3c2") if row.kind==1 else Color("#90634c")
		ball(n,0.32 if row.kind==0 else 0.4,color,Vector3(0,0.8,0))
		box(n,Vector3(0.52,0.65,0.4),color.darkened(0.35),Vector3(0,0.38,0))
		box(n,Vector3(0.16,0.16,0.35),color,Vector3(0,0.8,-0.32))
		actors.append(n)
	for row in state.resources:
		var n := obstacle(fixed_nodes,3 if row.kind==1 else 2,0.38 if row.kind==1 else 0.95)
		pose(n,row.p)
		resources.append(n)

func draw_state(state: Dictionary) -> void:
	for i in range(actors.size()):
		var row: Dictionary = state.actors[i]
		pose(actors[i],row.p,row.f,state.height if i==0 else 0.0)
		actors[i].visible = row.mode != 6
	# 资源冷却不能删除实体；建筑仅在权威快照消失时移除。
	while bushes.size() < state.bushes.size():
		var n := anchor(moving_nodes)
		ball(n,0.35,Color("#568d43"),Vector3(0,0.3,0))
		bushes.append(n)
	for i in range(bushes.size()):
		bushes[i].visible = i < state.bushes.size()
		if bushes[i].visible:
			pose(bushes[i],state.bushes[i].p)
	var live := {}
	for row in state.buildings:
		live[row.id] = true
		if not buildings.has(row.id):
			buildings[row.id] = obstacle(moving_nodes,7 if row.kind==1 else 1,0.65 if row.kind==1 else 1.25)
		pose(buildings[row.id],row.p,row.f)
	for id in buildings.keys():
		if not live.has(id):
			buildings[id].queue_free()
			buildings.erase(id)
	var player: Dictionary = state.actors[0]
	var up: Vector3 = player.p.normalized()
	var target: Vector3 = actors[0].position + up*0.9
	camera.position = target + up*4.0 - player.f*7.0
	camera.look_at(target,up)
	sun.light_energy = 0.25 + 1.0*maxf(0.0,sin((state.day-0.25)*TAU))
