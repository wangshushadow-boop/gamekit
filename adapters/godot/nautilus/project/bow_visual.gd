extends RefCounted
# 弓臂跟随持弓手，弦的两个端点取自装备模型，扣弦点随蓄力移向另一只手。
var mount:Node3D
var upper:MeshInstance3D
var lower:MeshInstance3D
var shaft:MeshInstance3D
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
	update(false,Vector3.FORWARD,Vector3.UP,Vector3.ZERO,0,false)

func segment(node:MeshInstance3D,a:Vector3,b:Vector3)->void:
	var delta:=b-a
	node.position=(a+b)*.5
	node.basis=Basis(Quaternion(Vector3.UP,delta.normalized())).scaled_local(Vector3(1,delta.length()/height,1))

func update(aiming:bool,front:Vector3,up:Vector3,hand:Vector3,charge:float,drawing:bool)->void:
	if not is_instance_valid(mount):return
	if aiming:
		var x:=-front.normalized()
		var z:=x.cross(up).normalized()
		mount.global_basis=Basis(x,z.cross(x),z)
	else:mount.basis=mount_rest
	var nock:=center
	if drawing:nock=center.lerp(mount.to_local(hand),charge)
	segment(upper,nock,center+Vector3.UP*height*.5)
	segment(lower,nock,center-Vector3.UP*height*.5)
	shaft.visible=drawing
	if drawing:
		shaft.position=nock-Vector3.RIGHT*.35
		shaft.rotation.y=PI*.5
