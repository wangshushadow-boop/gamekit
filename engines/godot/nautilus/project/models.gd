extends RefCounted
# 缓存引擎导入后的 PackedScene 与归一化变换。每个实例保留自己的骨架和动画。
var entries := {}
var scenes := {}
var action_scenes := {}
var offsets := {}
var gear_visuals:Array=[]
var building_visuals:Dictionary={}
var source_assets:Dictionary={}

func _init() -> void:
	var path:String=preload("res://data_paths.gd").data_root().path_join("config/presentation.yaml")
	var data:Variant=preload("res://input/bindings.gd").parse(FileAccess.get_file_as_string(path))
	if not valid_presentation(data):
		push_error("表现配置缺失或无效："+path)
		return
	# 构建产物保存导入后的模型路径，原始绑定用于判断哪些参数可在场景中调整。
	source_assets=data.assets
	gear_visuals=data.equipment
	building_visuals=data.buildings
	var raw = JSON.parse_string(FileAccess.get_file_as_string("res://art/catalog.json"))
	if raw is Dictionary:
		for row in raw.models:
			entries[row.id] = row

static func finite_number(value:Variant)->bool:
	return (value is int or value is float) and is_finite(float(value))

static func valid_vector(value:Variant,components:int=3)->bool:
	return value is Array and value.size()==components and value.all(finite_number)

static func valid_presentation(data:Variant)->bool:
	if not data is Dictionary or data.size()!=4 or data.get("schema_version")!=1:return false
	if not data.get("buildings") is Dictionary or data.buildings.is_empty():return false
	for id:String in data.buildings:
		if not id.is_valid_int() or str(id.to_int())!=id or id.to_int()<=0 or id.to_int()>2147483647:return false
		if data.buildings[id] not in ["bench","cabin","warehouse","farmland","furnace"]:return false
	if not data.get("assets") is Dictionary or data.assets.size()!=2:return false
	if not data.assets.get("scene_assets") is Dictionary or not data.assets.get("bindings") is Dictionary or data.assets.bindings.is_empty():return false
	for row in data.assets.bindings.values():
		if not row is Dictionary or not row.get("asset_id") is String or row.asset_id.is_empty():return false
		if not finite_number(row.get("height_m")) or row.height_m<=0 or not finite_number(row.get("rotation_rad")):return false
		if row.has("rig"):
			if not row.rig is Dictionary or not valid_vector(row.rig.get("grip_offset_m")):return false
			var q:Variant=row.rig.get("grip_quaternion")
			if not valid_vector(q,4) or not q.any(func(component):return component!=0):return false
	if not data.get("equipment") is Array or data.equipment.is_empty():return false
	for row in data.equipment:
		if not row is Dictionary or not row.get("visual") is String or row.visual.is_empty():return false
		if row.get("anchor")!="main_hand" and not GEAR_BONES.has(row.get("anchor")):return false
		if not row.get("parts") is Array or row.parts.is_empty():return false
		for part in row.parts:
			if not part is Dictionary or not valid_vector(part.get("size_m")) or part.size_m.min()<=0:return false
			if not valid_vector(part.get("position_m")) or not finite_number(part.get("rotation_z_rad")):return false
			if not part.get("color") is String or part.color.length()!=7 or not part.color.begins_with("#") or not Color.html_is_valid(part.color):return false
	return true

func instantiate(role: String) -> Node3D:
	var holder := Node3D.new()
	if not entries.has(role):
		push_error("缺少模型绑定：" + role)
		return holder
	var row: Dictionary = entries[role]
	# 角色的蒙皮来自原始资源，独立动作来自本次构建的合成模型。
	var model_file:=str(row.get("source_file",row.file))
	if not scenes.has(role):
		scenes[role] = load("res://art/" + model_file)
	var packed: PackedScene = scenes[role]
	if packed == null:
		push_error("模型导入失败：" + model_file)
		return holder
	var model: Node3D = packed.instantiate()
	holder.add_child(model)
	if row.has("rig"):
		for hidden in row.rig.hidden_nodes:
			var item = model.find_child(hidden,true,false)
			if item is Node3D: item.hide()
	if not offsets.has(role):
		var bounds = bounds_of(model,Transform3D.IDENTITY)
		if bounds == null or bounds.size.y <= 0:
			push_error("模型没有有效尺寸：" + role)
			return holder
		var scale_factor: float = row.height / bounds.size.y
		var basis := Basis(Vector3.UP,row.rotation).scaled(Vector3.ONE*scale_factor)
		var center: Vector3 = bounds.get_center()
		center.y = bounds.position.y
		offsets[role] = Transform3D(basis,-(basis*center))
	model.transform = offsets[role] * model.transform
	if row.has("rig"):
		attach_tool(model,holder,row.rig,role)
	var clips := model.find_children("*","AnimationPlayer",true,false)
	if not clips.is_empty():
		holder.set_meta("clips",clips[0])
	if row.has("animation_sources"):
		# 新动作必须成功安装；失败时保留可见基础网格并报错，不能静默通过验收。
		var count:=install_actions(role,row,model)
		if count>0:holder.set_meta("external_action_count",count)
		else:push_error("独立动作安装失败："+role)
	return holder

# 合成 GLB 仅作动作供体，不让其中的网格、蒙皮或 RESET 姿态覆盖基础角色。
# 动作只驱动同名骨骼的位置和旋转；模型比例由表现配置维护，不接收外部缩放或道具节点轨道。
func install_actions(role:String,row:Dictionary,model:Node3D)->int:
	if not action_scenes.has(role):
		action_scenes[role]=load("res://art/"+str(row.file))
	var packed:PackedScene=action_scenes[role]
	if packed==null:
		push_error("动作模型导入失败："+str(row.file))
		return 0
	var donor:Node=packed.instantiate()
	var from_players:=donor.find_children("*","AnimationPlayer",true,false)
	var to_players:=model.find_children("*","AnimationPlayer",true,false)
	if from_players.is_empty() or to_players.is_empty():
		donor.free()
		push_error("动作供体或基础角色缺少 AnimationPlayer："+role)
		return 0
	var source_player:AnimationPlayer=from_players[0]
	var target_player:AnimationPlayer=to_players[0]
	var source_root:Node=source_player.get_node_or_null(source_player.root_node)
	var target_root:Node=target_player.get_node_or_null(target_player.root_node)
	if source_root==null or target_root==null:
		donor.free()
		push_error("动画根节点无效："+role)
		return 0
	var library:=AnimationLibrary.new()
	var available:={}
	for clip_name in source_player.get_animation_list():
		available[str(clip_name).get_file().to_lower()]=clip_name
	for source in row.animation_sources:
		for wanted in source.clips:
			var key:=str(wanted).to_lower()
			# Godot 导入 glTF 时会将 _Loop 后缀转为动画循环标记。
			var imported:StringName=available.get(key,available.get(key.trim_suffix("_loop"),&""))
			if imported==&"":
				donor.free()
				push_error("动作缺失："+str(wanted))
				return 0
			var clip:=source_player.get_animation(imported).duplicate(true) as Animation
			for track in range(clip.get_track_count()-1,-1,-1):
				var kind:=clip.track_get_type(track)
				var path:=clip.track_get_path(track)
				if kind not in [Animation.TYPE_POSITION_3D,Animation.TYPE_ROTATION_3D] or path.get_subname_count()!=1:
					clip.remove_track(track)
					continue
				var node_path:=NodePath(str(path.get_concatenated_names()) if path.get_name_count()>0 else ".")
				var source_bone:Skeleton3D=source_root.get_node_or_null(node_path) as Skeleton3D
				if source_bone==null:
					clip.remove_track(track)
					continue
				var target_bone:Skeleton3D=target_root.get_node_or_null(node_path) as Skeleton3D
				var bone:=path.get_subname(0)
				if source_bone.find_bone(bone)<0 or target_bone==null or target_bone.find_bone(bone)<0:
					donor.free()
					push_error("动作骨骼路径不匹配："+str(wanted)+"/"+str(path))
					return 0
			if clip.get_track_count()==0 or library.add_animation(StringName(key),clip)!=OK:
				donor.free()
				push_error("动作没有有效骨骼轨道："+str(wanted))
				return 0
	donor.free()
	if target_player.add_animation_library(&"actions",library)!=OK:return 0
	return library.get_animation_list().size()

func bounds_of(node: Node, parent: Transform3D):
	var transform := parent
	if node is Node3D: transform *= node.transform
	if node is Node3D and not node.visible: return null
	var bounds = null
	if node is MeshInstance3D and node.mesh:
		bounds = transform * node.get_aabb()
	for child in node.get_children():
		var b = bounds_of(child,transform)
		if b != null: bounds = b if bounds == null else bounds.merge(b)
	return bounds

# 手部装备跟随实际挂点；防具为非蒙皮低模部件，优先绑定对应骨骼。
const GEAR_BONES={"off_hand":["handl"],"head":["head"],"chest":["chest","spine03","spine"],"leg_l":["upperlegl","thighl"],"leg_r":["upperlegr","thighr"],"foot_l":["footl"],"foot_r":["footr"]}
func find_bone(skeleton:Skeleton3D,names:Array)->int:
	for i in skeleton.get_bone_count():
		var name_text:=skeleton.get_bone_name(i).to_lower().replace(".","").replace("_","").replace("-","")
		if name_text in names:return i
	return -1

func attachment(skeleton:Skeleton3D,index:int)->BoneAttachment3D:
	var node:=BoneAttachment3D.new()
	skeleton.add_child(node)
	node.bone_idx=index
	return node

static func grip_orientation(q:Array)->Quaternion:
	# 先按最大分量缩放，避免转为引擎浮点数时上溢或下溢。
	var peak:float=maxf(maxf(absf(q[0]),absf(q[1])),maxf(absf(q[2]),absf(q[3])))
	return Quaternion(q[0]/peak,q[1]/peak,q[2]/peak,q[3]/peak).normalized()

const GRIP_GROUP:="nautilus_main_hand_"

func update_grip(tree:SceneTree,role:String)->void:
	var rig:Dictionary=entries[role].rig
	var offset:Array=rig.grip_offset_m
	var rotation:=grip_orientation(rig.grip_quaternion)
	# 可见模型、背包预览和隐藏的战斗采样模型共用同一套实际挂点。
	for tool:Node3D in tree.get_nodes_in_group(GRIP_GROUP+role):
		tool.position=Vector3(offset[0],offset[1],offset[2])*tool.scale.x
		tool.quaternion=rotation

func attach_tool(model: Node3D, holder: Node3D, rig: Dictionary, model_role:String) -> void:
	var rigs:=model.find_children("*","Skeleton3D",true,false)
	if rigs.is_empty():return
	var skeleton:Skeleton3D=rigs[0]
	var slot:=int(skeleton.find_bone(rig.main_hand))
	if slot<0:return
	var hand:=attachment(skeleton,slot)
	var tool:=Node3D.new()
	tool.add_to_group(GRIP_GROUP+model_role)
	hand.add_child(tool)
	tool.scale=Vector3.ONE/model.scale.y
	tool.position=Vector3(rig.grip_offset_m[0],rig.grip_offset_m[1],rig.grip_offset_m[2])/model.scale.y
	tool.quaternion=grip_orientation(rig.grip_quaternion)
	var pieces:Array=[]
	# 从骨架局部到 holder 的变换，兼容实例尚未加入场景树。
	var skeleton_to_holder:=Transform3D.IDENTITY
	var current:Node=skeleton
	while current!=holder:
		if current is Node3D:skeleton_to_holder=current.transform*skeleton_to_holder
		current=current.get_parent()
	for row in gear_visuals:
		var group:=Node3D.new()
		# KayKit 射箭动作使用左手持弓、右手扣弦。
		var role:String=str(row.get("role",""))
		var anchor_name:String="off_hand" if role=="bow" else row.anchor
		if anchor_name=="main_hand":
			tool.add_child(group)
		else:
			var index:=find_bone(skeleton,GEAR_BONES.get(anchor_name,[]))
			if index>=0:
				var socket:=attachment(skeleton,index)
				socket.add_child(group)
				if anchor_name=="off_hand":
					group.scale=Vector3.ONE/model.scale.y
					if role!="bow":group.set_meta("off_hand_bone",index)
					if role=="bow":group.set_meta("bow_bone",index)
					if role=="shield":
						group.set_meta("shield_bone",index)
						holder.set_meta("shield_bone",index)
						holder.set_meta("shield_mount",group)
				else:
					group.transform=(skeleton_to_holder*skeleton.get_bone_global_pose(index)).affine_inverse()
			else:
				holder.add_child(group)
				if anchor_name=="off_hand":group.position=Vector3(.55,.82,0)
		for part in row.parts:
			var mesh:=BoxMesh.new()
			mesh.size=Vector3(part.size_m[0],part.size_m[1],part.size_m[2])
			var mat:=StandardMaterial3D.new()
			mat.albedo_color=Color(part.color)
			mesh.material=mat
			var node:=MeshInstance3D.new()
			node.mesh=mesh
			group.add_child(node)
			node.position=Vector3(part.position_m[0],part.position_m[1],part.position_m[2])
			node.rotation.z=part.rotation_z_rad
			if part.get("role","")=="bow_string":
				group.set_meta("bow_string",node)
				holder.set_meta("bow_string",node)
			if role=="tool" and node.position!=Vector3.ZERO:holder.set_meta("axe_head",mat)
		if role=="bow":holder.set_meta("bow_mount",group)
		pieces.append([str(row.visual),group,role])
	# 武器碰撞与拖尾共用真实手部骨骼和装备局部变换；无需复制模型尺寸。
	holder.set_meta("weapon_skeleton",skeleton)
	holder.set_meta("aim_spine",find_bone(skeleton,["spine01","spine","chest"]))
	holder.set_meta("attack_upper_arms",[skeleton.find_bone("upperarm_r"),skeleton.find_bone("upperarm_l")])
	holder.set_meta("attack_hands",[slot,find_bone(skeleton,GEAR_BONES.off_hand)])
	holder.set_meta("weapon_bone",slot)
	holder.set_meta("weapon_mount",tool)
	holder.set_meta("gear_parts",pieces)
	set_equipment(holder,["tool"])

static func set_equipment(holder:Node3D,visuals:Array)->void:
	if holder.get_meta("gear_visuals",[])==visuals:return
	holder.set_meta("gear_visuals",visuals.duplicate())
	var parts:Array=holder.get_meta("gear_parts",[])
	# 显示集合由 C++ 占用规则过滤，不按武器类别再次推断。
	for part in parts:
		var group:Node3D=part[1]
		group.visible=part[0] in visuals
		if group.visible and part[2]=="bow" and group.has_meta("bow_string"):
			holder.set_meta("bow_mount",group)
			if group.has_meta("bow_bone"):holder.set_meta("bow_bone",group.get_meta("bow_bone"))
			holder.set_meta("bow_string",group.get_meta("bow_string"))
		if group.visible and part[2]=="shield" and group.has_meta("shield_bone"):
			holder.set_meta("shield_mount",group)
			holder.set_meta("shield_bone",group.get_meta("shield_bone"))

func animate(model: Node3D, names: Array, loop: bool, phase:float=-1.0, backwards:bool=false) -> bool:
	if names.is_empty() or not model.has_meta("clips"): return false
	var animator: AnimationPlayer = model.get_meta("clips")
	animator.speed_scale=-1.0 if backwards else 1.0
	if model.get_meta("pose","")==names[0] and phase<0:
		# 局部顿帧暂停过的循环动画必须恢复，不能永久停在上一帧。
		if not animator.is_playing():animator.play()
		return true
	var selected:StringName=&""
	for desired in names:
		# 优先使用独立动作库，即使基础角色自带同名动作。
		var action:=StringName("actions/"+str(desired).to_lower())
		if animator.has_animation(action):
			selected=action
			break
		for clip in animator.get_animation_list():
			if str(clip).get_file().to_lower() in [desired,str(desired).trim_suffix("_loop")]:
				selected=clip
				break
		if selected!=&"":break
		if phase>=0:continue # 精确战斗采样不能误选名称相似的动作
		for clip in animator.get_animation_list():
			if str(clip).to_lower().contains(desired):
				selected=clip
				break
		if selected!=&"":break
	if selected==&"":return false
	var animation:=animator.get_animation(selected)
	animation.loop_mode=Animation.LOOP_LINEAR if loop else Animation.LOOP_NONE
	if model.get_meta("pose","")!=names[0]:
		animator.play(selected,.12 if phase<0 else 0.0,1.0,backwards)
		model.set_meta("pose",names[0])
	if phase>=0:
		# 每次采样确保动画处于活动状态，立即应用骨骼，再暂停等待下一固定步。
		# 隐藏碰撞骨架与可见骨架走同一采样路径，不接受上一个动作的残留姿势。
		animator.stop()
		if model.has_meta("weapon_skeleton"):
			var skeleton:Skeleton3D=model.get_meta("weapon_skeleton")
			for bone in skeleton.get_bone_count():skeleton.reset_bone_pose(bone)
		animator.play(selected,0.0,1.0,backwards)
		animator.seek(clampf(phase,0.0,1.0)*animation.length,true)
		animator.advance(0.0)
		animator.pause()
	return true
