extends RefCounted
# 弓臂跟随持弓手，弦的两个端点取自装备模型，扣弦点随蓄力移向另一只手。
var mount:Node3D
var upper:MeshInstance3D
var lower:MeshInstance3D
var shaft:MeshInstance3D
var draw_hand:Node3D
var aiming:=false
var drawing:=false
var charge:=0.0
var orientation:=Basis.IDENTITY
var mount_rest:Basis
var upper_rest:Transform3D
var center:Vector3
var height:float

func configure(actor:Node3D)->void:
	var next:Node3D=actor.get_meta("bow_mount",null)
	if not is_instance_valid(next) or next==mount:return
	if is_instance_valid(mount):
		mount.basis=mount_rest
		if is_instance_valid(upper):
			upper.transform=upper_rest
	if is_instance_valid(lower):lower.queue_free()
	if is_instance_valid(shaft):shaft.queue_free()
	draw_hand=actor.get_meta("weapon_mount")
	var skeleton:Skeleton3D=actor.get_meta("weapon_skeleton")
	if not skeleton.skeleton_updated.is_connected(refresh):skeleton.skeleton_updated.connect(refresh)
	mount=next
	upper=actor.get_meta("bow_string")
	mount_rest=mount.basis
	upper_rest=upper.transform
	center=upper.position
	height=upper.mesh.size.y
	lower=upper.duplicate() as MeshInstance3D
	mount.add_child(lower)
	shaft=MeshInstance3D.new()
	var mesh:=BoxMesh.new()
	mesh.size=Vector3(.025,.025,.7)
	shaft.mesh=mesh
	mount.add_child(shaft)
	shaft.hide()
	update(Vector3.ZERO,Vector3.UP,Vector3.FORWARD,0,false)

func segment(node:MeshInstance3D,a:Vector3,b:Vector3)->void:
	var delta:=b-a
	node.position=(a+b)*.5
	node.basis=Basis(Quaternion(Vector3.UP,delta.normalized())).scaled_local(Vector3(1,delta.length()/height,1))

static func aim_basis(front:Vector3,up:Vector3,facing:Vector3)->Basis:
	var x:=-front.normalized()
	var z:=x.cross(up).normalized()
	if z.is_zero_approx():z=(-facing).cross(up).normalized()
	return Basis(x,z.cross(x),z)

func update(front:Vector3,up:Vector3,facing:Vector3,draw_charge:float,is_drawing:bool)->void:
	aiming=not front.is_zero_approx()
	if aiming:orientation=aim_basis(front,up,facing)
	charge=draw_charge
	drawing=is_drawing
	refresh()

# 骨骼修改器执行后手部挂点还会更新，此时重新对齐弓身与扣弦点。
func refresh()->void:
	if not is_instance_valid(mount) or not mount.visible:return
	if aiming:mount.global_basis=orientation
	else:mount.basis=mount_rest
	var nock:=center
	if drawing:nock=center.lerp(mount.to_local(draw_hand.global_position),charge)
	segment(upper,nock,center+Vector3.UP*height*.5)
	segment(lower,nock,center-Vector3.UP*height*.5)
	shaft.visible=drawing
	if drawing:
		shaft.position=nock-Vector3.RIGHT*.35
		shaft.rotation.y=PI*.5
