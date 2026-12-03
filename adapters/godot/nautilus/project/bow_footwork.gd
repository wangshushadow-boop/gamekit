extends SkeletonModifier3D
# 上身保持举弓动画，下身按实际行走距离采样已有步行动作。
var walk:Animation
var tracks:Dictionary={}
var time:=0.0

func configure(skeleton:Skeleton3D,animator:AnimationPlayer)->void:
	active=false
	for key in animator.get_animation_list():
		if str(key).get_file().to_lower().trim_suffix("_loop")=="walk":
			walk=animator.get_animation(key)
			break
	if not walk:return
	for i in walk.get_track_count():
		var path:=walk.track_get_path(i)
		if walk.track_get_type(i)!=Animation.TYPE_ROTATION_3D or path.get_subname_count()!=1:continue
		var bone_name:=str(path.get_subname(0))
		if bone_name.begins_with("thigh_") or bone_name.begins_with("calf_") or bone_name.begins_with("foot_") or bone_name.begins_with("ball_"):
			var bone:=skeleton.find_bone(bone_name)
			if bone>=0:tracks[i]=bone

func advance_step(distance_m:float,enabled:bool)->void:
	active=enabled and not tracks.is_empty()
	if active:time=fposmod(time+distance_m*walk.length/1.4,walk.length)

func _process_modification_with_delta(_delta:float)->void:
	for i:int in tracks:
		get_skeleton().set_bone_pose_rotation(tracks[i],walk.rotation_track_interpolate(i,time))
