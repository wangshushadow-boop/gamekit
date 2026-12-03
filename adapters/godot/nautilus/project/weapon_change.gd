extends SkeletonModifier3D
# 取实际持械手的父骨链，将手臂收向腰侧，再平滑放回当前行走/待机姿势。
var upper:=-1
var lower:=-1

func configure(skeleton:Skeleton3D,hand:int)->bool:
	if hand<0:return false
	lower=skeleton.get_bone_parent(hand)
	if lower<0:return false
	upper=skeleton.get_bone_parent(lower)
	active=false
	return upper>=0

func set_phase(phase:float)->void:
	active=phase>=0 and phase<1
	influence=smoothstep(0.0,1.0,1.0-absf(2.0*phase-1.0)) if active else 0.0

func _process_modification_with_delta(_delta:float)->void:
	var skeleton:=get_skeleton()
	# 仅叠加右上臂和前臂的局部转动，腿、根骨及隐藏命中骨架继续原来的动作。
	skeleton.set_bone_pose_rotation(upper,skeleton.get_bone_pose_rotation(upper)*Quaternion(Vector3.FORWARD,.48))
	skeleton.set_bone_pose_rotation(lower,skeleton.get_bone_pose_rotation(lower)*Quaternion(Vector3.RIGHT,-.72))
