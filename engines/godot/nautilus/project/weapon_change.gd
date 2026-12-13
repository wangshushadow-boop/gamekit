extends SkeletonModifier3D
# 配置动作片段驱动两侧手臂，保留原有腿部步行和根运动；不再固定旋转右臂。
var animator:AnimationPlayer
var arm_bones:Dictionary={}
var rotation_tracks:Dictionary={}
var clip:Animation
var clip_name:String=""
var sample_phase:=0.0

func configure(skeleton:Skeleton3D,source:AnimationPlayer)->bool:
	animator=source
	active=false
	if animator==null:return false
	for index in skeleton.get_bone_count():
		var name_text:String=skeleton.get_bone_name(index).to_lower().replace("_","").replace(".","").replace("-","")
		for prefix in ["clavicle","shoulder","upperarm","lowerarm","forearm","hand","thumb","index","middle","ring","pinky"]:
			if name_text.begins_with(prefix):arm_bones[index]=true;break
	return not arm_bones.is_empty()

func select_clip(wanted:String)->bool:
	clip_name=wanted
	clip=null
	rotation_tracks.clear()
	var key:=StringName("actions/"+wanted.to_lower())
	if animator.has_animation(key):clip=animator.get_animation(key)
	else:
		for candidate in animator.get_animation_list():
			if str(candidate).get_file().to_lower()==wanted.to_lower():
				clip=animator.get_animation(candidate)
				break
	if clip==null or clip.length<=0:return false
	var skeleton:=get_skeleton()
	for track in clip.get_track_count():
		var path:=clip.track_get_path(track)
		if clip.track_get_type(track)!=Animation.TYPE_ROTATION_3D or path.get_subname_count()!=1 or clip.track_get_key_count(track)==0:continue
		var index:=skeleton.find_bone(path.get_subname(0))
		if arm_bones.has(index):rotation_tracks[index]=track
	return not rotation_tracks.is_empty()

func set_phase(phase:float,wanted:String)->void:
	active=phase>=0 and phase<1
	if active and wanted!=clip_name:
		if not select_clip(wanted):
			push_error("换装动画缺失或没有手臂轨道："+wanted)
			active=false
	if active and rotation_tracks.is_empty():active=false
	sample_phase=clampf(phase,0.0,1.0)
	influence=smoothstep(0.0,1.0,1.0-absf(2.0*sample_phase-1.0)) if active else 0.0

func _process_modification_with_delta(_delta:float)->void:
	var skeleton:=get_skeleton()
	if skeleton==null or clip==null:return
	for index in rotation_tracks:
		skeleton.set_bone_pose_rotation(int(index),clip.rotation_track_interpolate(int(rotation_tracks[index]),sample_phase*clip.length).normalized())
