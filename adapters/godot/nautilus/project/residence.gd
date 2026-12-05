extends Node3D

const TIMBER := Color("#654435")
const PLASTER := Color("#f4d8a1")
const TILE := Color("#ad4932")
const WOOD := Color("#b17c49")

var roof := Node3D.new()
var walls: Array[MeshInstance3D] = []
var materials := {}
var cube := BoxMesh.new()

func block(parent:Node3D, center:Vector3, size_m:Vector3, tint:Color) -> MeshInstance3D:
	if not materials.has(tint):
		var material := StandardMaterial3D.new()
		material.albedo_color=tint
		materials[tint]=material
	var part := MeshInstance3D.new()
	part.mesh=cube
	part.material_override=materials[tint]
	part.position=center
	part.scale=size_m
	parent.add_child(part)
	return part

func wall(center:Vector3, size_m:Vector3) -> Node3D:
	var group := Node3D.new()
	add_child(group)
	walls.append(block(group,center,size_m,PLASTER))
	return group

func fence(a:Vector3,b:Vector3) -> void:
	for h in [0.29,0.68]:
		block(self,(a+b)*0.5+Vector3.UP*h,(b-a).abs()+Vector3(0.11,0.13,0.11),WOOD)
	var count:=ceili(a.distance_to(b))
	for i in range(count+1):
		var p:=a.lerp(b,float(i)/count)
		block(self,p+Vector3.UP*0.35,Vector3(0.18,1.2,0.18),TIMBER)
		block(self,p+Vector3.UP*0.95,Vector3(0.22,0.09,0.22),WOOD)

func _ready() -> void:
	add_child(roof)
	# 以出生点前方六米为中心，门与院门对齐。尺寸对应 collision.cpp。
	wall(Vector3(0,1.45,-2.5),Vector3(6,3.5,0.3))
	block(self,Vector3(0,0.1,0),Vector3(6,0.8,5),WOOD)
	block(self,Vector3(0,0.505,0.3),Vector3(1.5,0.02,2.4),Color("#397e76"))
	for side:float in [-1.0,1.0]:
		var flank:=wall(Vector3(3*side,1.45,0),Vector3(0.3,3.5,5))
		for z in [-2.5,2.5]:
			block(flank,Vector3(3*side,1.45,z),Vector3(0.36,3.5,0.36),TIMBER)
		var front:=wall(Vector3(2*side,1.45,2.5),Vector3(2,3.5,0.3))
		block(front,Vector3(side,1.45,2.5),Vector3(0.3,3.5,0.36),TIMBER)
		block(front,Vector3(2*side,1.65,2.68),Vector3(1.2,1.28,0.1),TIMBER)
		for dx in [-0.26,0.26]:
			block(front,Vector3(2*side+dx,1.65,2.74),Vector3(0.46,1.08,0.06),Color("#7eb4bd"))
		block(front,Vector3(2*side,1.03,2.76),Vector3(1.32,0.12,0.25),WOOD)
		var panel:=block(roof,Vector3(1.7*side,3.85,0),Vector3(3.9,0.22,6),TILE)
		panel.rotation.z=-side*atan(0.5)
		fence(Vector3(3*side,0,2.5),Vector3(3*side,0,6))
		fence(Vector3(side,0,6),Vector3(3*side,0,6))
	# 逐层收窄封闭山墙，屋顶与山墙在进入时一起隐藏。
	for i in range(10):
		block(roof,Vector3(0,3.2+i*0.15,0),Vector3(6.1-i*0.6,0.16,5.25),WOOD)
	block(roof,Vector3(0,4.73,0),Vector3(0.22,0.2,6.1),TIMBER)
	block(roof,Vector3(-1.6,4.25,-1.2),Vector3(0.65,1.7,0.65),Color("#856257"))
	block(roof,Vector3(-1.6,5.1,-1.2),Vector3(0.79,0.16,0.79),TIMBER)
	block(roof,Vector3(0,2.93,2.5),Vector3(2.25,0.54,0.38),TIMBER)
	for i in range(5):
		var top:=0.5-0.1*i
		block(self,Vector3(0,(top-0.35)*0.5,2.7+0.4*i),Vector3(1.68,top+0.35,0.4),Color("#bfa887"))

func cutaway(player:Vector3,eye:Vector3) -> void:
	var p:=to_local(player)
	var c:=to_local(eye)
	var inside:=absf(p.x)<3.1 and absf(p.z)<2.7 and p.y<3.2
	var top:=AABB(Vector3(-3.5,2.65,-3),Vector3(7,2.6,6))
	roof.visible=not inside and top.intersects_segment(p+Vector3.UP,c)==null
	for part in walls:
		var bounds:=AABB(part.position-part.scale*0.5,part.scale).grow(0.28)
		part.get_parent().visible=bounds.intersects_segment(p+Vector3.UP,c)==null
