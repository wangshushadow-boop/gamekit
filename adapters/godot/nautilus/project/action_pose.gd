extends SkeletonModifier3D
# 可见骨架在动画之后叠加，同步采样骨架在精确 seek 后使用同一个变换。
var actor:Node3D
var direction:=Vector3.ZERO

func _process_modification_with_delta(_dt:float)->void:
	apply_offset(actor,direction)

static func apply_offset(model:Node3D,aim:Vector3)->void:
	var bone:=int(model.get_meta("aim_spine",-1))
	if bone<0 or aim.is_zero_approx():return
	var local:=model.global_basis.inverse()*aim
	var yaw:=clampf(atan2(-local.x,-local.z),-PI/3,PI/3)
	var pitch:=clampf(atan2(local.y,Vector2(local.x,local.z).length()),-PI*.4,PI*.4)
	var offset:=Basis(Vector3.UP,yaw)*Basis(Vector3.RIGHT,pitch)
	var skeleton:Skeleton3D=model.get_meta("weapon_skeleton")
	var parent:=skeleton.get_bone_parent(bone)
	var basis:=model.global_basis.inverse()*skeleton.global_basis
	if parent>=0:basis=basis*skeleton.get_bone_global_pose(parent).basis
	basis=basis.orthonormalized()
	var base:=skeleton.get_bone_pose_rotation(bone)
	skeleton.set_bone_pose_rotation(bone,(basis.inverse()*offset*basis).get_rotation_quaternion()*base)
