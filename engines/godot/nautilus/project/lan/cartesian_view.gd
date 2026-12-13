extends Node3D

# 局部米制空间独立显示，不能把位置归一化为星球法线。
var camera:=Camera3D.new()
var grid:=Node3D.new()
var actors:Dictionary={}
var targets:Dictionary={}

func build(kind:int)->void:
	add_child(camera)
	camera.make_current()
	add_child(grid)
	var shades:=[Color("182437"),Color("173149"),Color("453928"),Color("302339")]
	var base:Color=shades[kind]
	var environment:=Environment.new()
	environment.background_mode=Environment.BG_COLOR
	environment.background_color=base.darkened(.42)
	camera.environment=environment
	for index in range(-12,13):
		for axis in [0,1]:
			var line:=BoxMesh.new()
			line.size=Vector3(.026,.014,48) if axis==0 else Vector3(48,.014,.026)
			var node:=shape(grid,line,base.lightened(.23 if index%4==0 else .1))
			node.position=Vector3(index*2,0,0) if axis==0 else Vector3(0,0,index*2)

func shape(parent:Node3D,mesh:Mesh,color:Color)->MeshInstance3D:
	var node:=MeshInstance3D.new()
	node.mesh=mesh
	var material:=StandardMaterial3D.new()
	material.shading_mode=BaseMaterial3D.SHADING_MODE_UNSHADED
	material.albedo_color=color
	node.material_override=material
	parent.add_child(node)
	return node

func sync(packet:Dictionary)->void:
	targets.clear()
	for row in packet.residents:
		var id:=int(row[0])
		var pos:=Vector3(row[1][0],row[1][1],row[1][2])
		targets[id]=pos
		if actors.has(id):continue
		var body:=Node3D.new()
		add_child(body)
		actors[id]=body
		body.position=pos
		var capsule:=CapsuleMesh.new()
		capsule.height=1.7
		capsule.radius=.36
		shape(body,capsule,Color("ffd789") if id==int(packet["self"]) else Color("73e8cd")).position.y=.85
		var label:=Label3D.new()
		label.text="我" if id==int(packet["self"]) else str(id)
		label.billboard=BaseMaterial3D.BILLBOARD_ENABLED
		label.position.y=2.1
		body.add_child(label)
	for id in actors.keys():
		if not targets.has(id):
			actors[id].queue_free()
			actors.erase(id)

func follow(id:int,dt:float)->void:
	if not actors.has(id):return
	for key in actors:
		var node:Node3D=actors[key]
		node.position=node.position.lerp(targets[key],1.-exp(-22.*dt))
	var center:Vector3=actors[id].position
	grid.position=Vector3(floor(center.x/8.)*8.,floor(center.y/4.)*4.,floor(center.z/8.)*8.)
	camera.position=center+Vector3(0,10,11)
	camera.look_at(center)
