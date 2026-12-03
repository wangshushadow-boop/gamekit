extends SkeletonModifier3D
# 使用原生骨骼修改器，在基础动画之后叠加准备姿态；不修改基础动画时间、根位移或碰撞骨架。
var target_rotations:Dictionary={}
var target_positions:Dictionary={}
var config:Dictionary={}

static func load_config(path:String)->Dictionary:
	var lines:=PackedStringArray()
	for line in FileAccess.get_file_as_string(path).split("\n"):
		if not line.strip_edges().begins_with("#"):lines.append(line)
	var data:Variant=JSON.parse_string("\n".join(lines))
	if not data is Dictionary:
		push_error("运动表现配置缺失")
		return {}
	for key in ["jump_prepare_sample_phase","jump_prepare_idle_weight","jump_prepare_move_weight","roll_turn_in_phase","roll_turn_out_phase"]:
		if not data.has(key) or not (data[key] is float or data[key] is int) or float(data[key])<0 or float(data[key])>1:
			push_error("运动表现配置非法："+key)
			return {}
	if not data.has("jump_prepare_clip") or not data.jump_prepare_clip is String or not data.has("jump_prepare_blend_speed") or float(data.jump_prepare_blend_speed)<=0:
		push_error("跳跃准备配置非法")
		return {}
	if float(data.roll_turn_in_phase)<=0 or float(data.roll_turn_out_phase)>=1 or float(data.roll_turn_in_phase)>=float(data.roll_turn_out_phase):
		push_error("翻滚转向配置非法")
		return {}
	return data

func configure(skeleton:Skeleton3D,animator:AnimationPlayer,settings:Dictionary)->bool:
	config=settings
	var wanted:String=str(config.jump_prepare_clip).to_lower().trim_suffix("_loop")
	var clip:Animation=null
	for key in animator.get_animation_list():
		if str(key).get_file().to_lower().trim_suffix("_loop")==wanted:
			clip=animator.get_animation(key)
			break
	if clip==null or clip.length<=0:return false
	var time_s:float=clip.length*float(config.jump_prepare_sample_phase)
	for track in range(clip.get_track_count()):
		var path:NodePath=clip.track_get_path(track)
		if path.get_subname_count()!=1 or clip.track_get_key_count(track)==0:continue
		var bone:StringName=path.get_subname(0)
		var index:int=skeleton.find_bone(bone)
		if index<0:continue
		var name_text:String=str(bone).to_lower().replace("_","").replace(".","").replace("-","")
		# 根节点转动与水平位移由游戏控制，不纳入蓄力混合。
		if name_text=="root" or skeleton.get_bone_parent(index)<0:continue
		if clip.track_get_type(track)==Animation.TYPE_ROTATION_3D:
			target_rotations[index]=clip.rotation_track_interpolate(track,time_s).normalized()
		elif clip.track_get_type(track)==Animation.TYPE_POSITION_3D and name_text in ["hips","hip","pelvis"]:
			target_positions[index]=clip.position_track_interpolate(track,time_s)
	influence=0.0
	active=false
	return not target_rotations.is_empty()

func set_charge(charge:float,moving:bool,dt:float,immediate_clear:bool=false)->void:
	var maximum:float=float(config.jump_prepare_move_weight if moving else config.jump_prepare_idle_weight)
	var target:float=smoothstep(0.0,1.0,clampf(charge,0.0,1.0))*maximum
	influence=0.0 if immediate_clear else move_toward(influence,target,float(config.jump_prepare_blend_speed)*dt)
	# 骨架的修改器影响权重由引擎混合，无需每帧累加旧骨骼旋转。
	active=influence>0.0001

func _process_modification_with_delta(_delta:float)->void:
	var skeleton:Skeleton3D=get_skeleton()
	if skeleton==null:return
	for index in target_rotations:
		skeleton.set_bone_pose_rotation(int(index),target_rotations[index])
	for index in target_positions:
		skeleton.set_bone_pose_position(int(index),target_positions[index])
