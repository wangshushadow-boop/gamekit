extends SkeletonModifier3D
# 可见骨架在动画之后叠加，同步采样骨架在精确 seek 后使用同一个变换。
var actor:Node3D
var direction:=Vector3.ZERO
var attack_socket:=-1

func _process_modification_with_delta(_dt:float)->void:
	apply_offset(actor,direction,attack_socket)

static func apply_offset(model:Node3D,aim:Vector3,socket:int)->void:
	var bone:=int(model.get_meta("aim_spine",-1))
	if bone<0 or aim.is_zero_approx():return
	var local:=model.global_basis.inverse()*aim
	var yaw:=clampf(atan2(-local.x,-local.z),-PI/3,PI/3)
	var pitch:=clampf(atan2(local.y,Vector2(local.x,local.z).length()),-PI*.4,PI*.4)
	var offset:=Basis(Vector3.UP,yaw)*Basis(Vector3.RIGHT,pitch)
	var skeleton:Skeleton3D=model.get_meta("weapon_skeleton")
	rotate_bone(model,skeleton,bone,offset)
	if socket not in [0,1] or is_zero_approx(pitch):return
	# 横斩时手臂在身体侧面，绕身体的左右轴俯仰无法充分抬手。
	# 在当前肩到手的竖直平面里补足仰角，保留原招式的横扫方向和肘部动作。
	var arm:int=model.get_meta("attack_upper_arms")[socket]
	var hand:int=model.get_meta("attack_hands")[socket]
	if arm<0 or hand<0:return
	var reach:=skeleton.get_bone_global_pose(hand).origin-skeleton.get_bone_global_pose(arm).origin
	reach=model.global_basis.inverse()*skeleton.global_basis*reach
	var horizontal:=reach.slide(Vector3.UP)
	if horizontal.is_zero_approx():return
	var elevation:=atan2(reach.y,horizontal.length())
	var lift:=clampf(pitch-elevation,minf(0.0,pitch),maxf(0.0,pitch))
	rotate_bone(model,skeleton,arm,Basis(horizontal.normalized().cross(Vector3.UP),lift))

static func rotate_bone(model:Node3D,skeleton:Skeleton3D,bone:int,offset:Basis)->void:
	var parent:=skeleton.get_bone_parent(bone)
	var basis:=model.global_basis.inverse()*skeleton.global_basis
	if parent>=0:basis=basis*skeleton.get_bone_global_pose(parent).basis
	basis=basis.orthonormalized()
	var base:=skeleton.get_bone_pose_rotation(bone)
	skeleton.set_bone_pose_rotation(bone,(basis.inverse()*offset*basis).get_rotation_quaternion()*base)
