extends Node3D

# 只有出生区的视觉参照，没有碰撞、设施入口或可操作目标。
const Parts=preload("res://facility_visual.gd")
var tiles:=Node3D.new()
var stars:MultiMeshInstance3D

func build(kind:int)->void:
	add_child(tiles)
	match kind:
		1:
			name="Orbit"
			orbit()
		2:
			name="Atrium"
			deck(Color("544557"),Color("bea37f"))
			atrium()
		3:
			name="Ruins"
			deck(Color("352d49"),Color("17162c"))
			ruins()

func follow(center:Vector3)->void:
	# 星空在远景，地砖按整块平移。地标不随镜头移动。
	if stars:
		stars.position=center
		tiles.position=center.snapped(Vector3.ONE*4.)
	else:
		position.y=center.y
		tiles.position=Vector3(snappedf(center.x,8.),0,snappedf(center.z,8.))

func ring(at:Vector3,radius:float,width:float,color:Color)->MeshInstance3D:
	var hoop:=TorusMesh.new()
	hoop.inner_radius=radius-width
	hoop.outer_radius=radius+width
	hoop.ring_segments=6
	var node:=Parts.part(self,hoop,at,color)
	node.material_override.shading_mode=BaseMaterial3D.SHADING_MODE_UNSHADED
	return node

func orbit()->void:
	stars=MultiMeshInstance3D.new()
	var field:=MultiMesh.new()
	field.transform_format=MultiMesh.TRANSFORM_3D
	field.mesh=BoxMesh.new()
	field.instance_count=850
	var rng:=RandomNumberGenerator.new()
	rng.seed=83
	for i in field.instance_count:
		var point:=Vector3(rng.randf_range(-98,98),rng.randf_range(-54,54),-80)
		var size:=rng.randf_range(.08,.29)
		field.set_instance_transform(i,Transform3D(Basis.IDENTITY.scaled(Vector3.ONE*size),point))
	stars.multimesh=field
	stars.rotation.x=-.65
	stars.cast_shadow=GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	var light:=StandardMaterial3D.new()
	light.shading_mode=BaseMaterial3D.SHADING_MODE_UNSHADED
	light.albedo_color=Color("abc9ef")
	stars.material_override=light
	add_child(stars)
	# 离开航标后仍可通过每隔四米的稀疏光点看清平移和升降。
	var references:=MultiMeshInstance3D.new()
	var points:=MultiMesh.new()
	points.transform_format=MultiMesh.TRANSFORM_3D
	points.mesh=field.mesh
	points.instance_count=11*11*11
	for i in points.instance_count:
		var p:=Vector3(i%11,floori(i/11.)%11,floori(i/121.))-Vector3.ONE*5.
		points.set_instance_transform(i,Transform3D(Basis.IDENTITY.scaled(Vector3.ONE*.035),p*4.+Vector3.ONE*2.))
	references.multimesh=points
	references.material_override=light
	references.cast_shadow=GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	tiles.add_child(references)
	var planet:=SphereMesh.new()
	planet.radius=5.
	planet.height=10.
	var center:=Vector3(-14,-7,-18)
	Parts.part(self,planet,center,Color("3778ac"))
	for r in [6.5,7.,8.]:
		ring(center,r,.13,Color("90d6ea")).rotation.z=-.34
	# 原点的水平航标和分层灯环给升降提供固定高度参照。
	ring(Vector3.ZERO,4.,.025,Color("4083ad"))
	for level in range(-3,4):
		ring(Vector3(4,level*2,-4),.65,.055,Color("ffd07e") if level==0 else Color("5abecf"))

func deck(stone:Color,joint:Color)->void:
	Parts.box(tiles,Vector3(64,.2,64),Vector3(0,-.11,0),stone)
	for i in range(-15,16):
		Parts.box(tiles,Vector3(.027,.01,64),Vector3(2*i,0,0),joint)
		Parts.box(tiles,Vector3(64,.01,.027),Vector3(0,0,2*i),joint)

func atrium()->void:
	var gold:=Color("ffc16c")
	var ivory:=Color("e3cba9")
	# 金色中轴铺装和悬空的黑洞徽记标出主厅正面。
	Parts.box(self,Vector3(4,.02,24),Vector3(0,.017,0),Color("894441"))
	for side in [-1,1]:
		Parts.box(self,Vector3(.09,.02,24),Vector3(1.8*side,.03,0),gold)
		for z in [-9,-4,1,6]:
			Parts.box(self,Vector3(1.2,.5,1.2),Vector3(7*side,.25,z),gold)
			Parts.box(self,Vector3(.8,4,.8),Vector3(7*side,2.5,z),ivory)
		Parts.box(self,Vector3(1.2,.4,17),Vector3(7*side,4.6,-1.5),gold)
	for r in [2.75,3.]:
		ring(Vector3(0,.04,0),r,.04,gold)
	var emblem:=Vector3(0,2.2,-8)
	var core:=SphereMesh.new()
	core.radius=1.
	core.height=2.
	Parts.part(self,core,emblem,Color("100c1b"))
	ring(emblem,1.1,.06,ivory).rotation.x=PI/2
	ring(emblem,1.8,.11,gold).rotation.z=.28

func ruins()->void:
	var violet:=Color("c482ff")
	for r in [2.,4.,4.3]:
		ring(Vector3(0,.025,0),r,.035,violet)
	# 断柱围绕场地，前方两根高柱与悬晶组成遗迹门楣。
	for side in [-1,1]:
		for z in [-6,0,6]:
			var x:float=side*(3. if z==-6 else 7.)
			var height:=3.8 if z==-6 else 1.25
			var pillar:=CylinderMesh.new()
			pillar.radial_segments=5
			pillar.height=height
			pillar.bottom_radius=.88
			pillar.top_radius=.5
			Parts.part(self,pillar,Vector3(x,height/2,z),Color("665875"))
			ring(Vector3(x,height-.35,z),.59,.07,violet)
	var crystal:=PrismMesh.new()
	crystal.size=Vector3(1.3,1.3,.8)
	for side in [-1,1]:
		var facet:=Parts.part(self,crystal,Vector3(0,2.4+.65*side,-6),violet)
		if side<0:facet.rotation.z=PI
