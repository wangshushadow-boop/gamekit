extends RefCounted
# 家园设施与放置虚影复用相同几何，表现部件及颜色不参与权威碰撞。
static func part(root:Node3D,mesh:PrimitiveMesh,at:Vector3,color:Color)->MeshInstance3D:
	var node:=MeshInstance3D.new()
	var material:=StandardMaterial3D.new()
	material.albedo_color=color
	node.mesh=mesh
	node.material_override=material
	node.position=at
	root.add_child(node)
	return node

static func box(root:Node3D,size:Vector3,at:Vector3,color:Color)->MeshInstance3D:
	var shape:=BoxMesh.new()
	shape.size=size
	return part(root,shape,at,color)

static func ring(root:Node3D,bottom:float,top:float,height:float,y:float,color:Color)->void:
	var shape:=CylinderMesh.new()
	shape.radial_segments=12
	shape.rings=0
	shape.top_radius=top
	shape.bottom_radius=bottom
	shape.height=height
	part(root,shape,Vector3(0,y,0),color)

static func create(visual:String)->Node3D:
	var root:=Node3D.new()
	match visual:
		"warehouse":
			box(root,Vector3(1.45,.76,.83),Vector3(0,.41,0),Color("#925b35"))
			box(root,Vector3(1.52,.14,.91),Vector3(0,.84,0),Color("#ba8854"))
			for x in [-.5,.5]:
				box(root,Vector3(.1,.86,.93),Vector3(x,.46,0),Color("#485354"))
			box(root,Vector3(.16,.19,.06),Vector3(0,.66,-.46),Color("#d2ab57"))
		"farmland":
			box(root,Vector3(1.75,.14,1.6),Vector3(0,.07,0),Color("#855936"))
			for x in [-.56,0,.56]:
				box(root,Vector3(.29,.09,1.47),Vector3(x,.16,0),Color("#65442e"))
		"furnace":
			for x in [-.36,.36]:
				for z in [-.3,.3]:
					box(root,Vector3(.18,.32,.18),Vector3(x,.16,z),Color("#554a42"))
			ring(root,.39,.59,.44,.43,Color("#39655d"))
			ring(root,.59,.44,.29,.795,Color("#467267"))
			ring(root,.49,.52,.07,.97,Color("#c59754"))
			ring(root,.49,.19,.14,1.075,Color("#6c8270"))
			ring(root,.08,.11,.12,1.195,Color("#c59754"))
	if visual in ["farmland","furnace"]:
		var active:=Node3D.new()
		active.name="Active"
		root.add_child(active)
		var ready:=Node3D.new()
		ready.name="Ready"
		root.add_child(ready)
		if visual=="farmland":
			for x in [-.56,0,.56]:
				for z in [-.45,0,.45]:
					var leaf:=box(active,Vector3(.09,.20,.10),Vector3(x,.28,z),Color("#52945d"))
					leaf.rotation.z=.3
					box(ready,Vector3(.14,.10,.14),Vector3(x,.42,z),Color("#cb99c6"))
		else:
			ring(active,.31,.21,.09,.22,Color("#e47349"))
			ring(ready,.095,.13,.055,1.27,Color("#e9c367"))
		set_phase(root,0)
	return root

static func set_phase(model:Node3D,phase:int)->void:
	var active:=model.get_node_or_null("Active") as Node3D
	var ready:=model.get_node_or_null("Ready") as Node3D
	if active:active.visible=phase!=0
	if ready:ready.visible=phase==2

static func preview_material(allowed:bool)->StandardMaterial3D:
	var mat:=StandardMaterial3D.new()
	mat.transparency=BaseMaterial3D.TRANSPARENCY_ALPHA
	mat.shading_mode=BaseMaterial3D.SHADING_MODE_UNSHADED
	mat.albedo_color=Color(.25,.85,.52,.6) if allowed else Color(1,.32,.23,.6)
	return mat
