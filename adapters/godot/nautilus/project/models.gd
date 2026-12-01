extends RefCounted
# 缓存引擎导入后的 PackedScene 与归一化变换。每个实例保留自己的骨架和动画。
var entries := {}
var scenes := {}
var offsets := {}

func _init() -> void:
	var raw = JSON.parse_string(FileAccess.get_file_as_string("res://art/catalog.json"))
	if raw is Dictionary:
		for row in raw.models:
			entries[row.id] = row

func instantiate(role: String) -> Node3D:
	var holder := Node3D.new()
	if not entries.has(role):
		push_error("缺少模型绑定：" + role)
		return holder
	var row: Dictionary = entries[role]
	if not scenes.has(role):
		scenes[role] = load("res://art/" + str(row.file))
	var packed: PackedScene = scenes[role]
	if packed == null:
		push_error("模型导入失败：" + str(row.file))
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
		attach_tool(model,holder,row.rig)
	var clips := model.find_children("*","AnimationPlayer",true,false)
	if not clips.is_empty():
		holder.set_meta("clips",clips[0])
	return holder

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

func attach_tool(model: Node3D, holder: Node3D, rig: Dictionary) -> void:
	var rigs := model.find_children("*","Skeleton3D",true,false)
	if rigs.is_empty(): return
	var skeleton: Skeleton3D = rigs[0]
	var slot := int(skeleton.find_bone(rig.main_hand))
	if slot < 0: return
	var hand := BoneAttachment3D.new()
	skeleton.add_child(hand)
	hand.bone_idx = slot
	var tool := Node3D.new()
	hand.add_child(tool)
	# 资源绑定以米配置；消除导入模型缩放对手持工具尺寸的影响。
	tool.scale = Vector3.ONE / model.scale.y
	tool.position = Vector3(rig.grip_offset_m[0],rig.grip_offset_m[1],rig.grip_offset_m[2])/model.scale.y
	tool.rotation = Vector3(rig.grip_rotation_rad[0],rig.grip_rotation_rad[1],rig.grip_rotation_rad[2])
	for part in [[Vector3(.065,.53,.065),Vector3.ZERO,Color.SADDLE_BROWN],[Vector3(.22,.15,.08),Vector3(.085,.205,0),Color.SLATE_GRAY]]:
		var piece := MeshInstance3D.new()
		var box := BoxMesh.new()
		box.size = part[0]
		var mat := StandardMaterial3D.new()
		mat.albedo_color = part[2]
		box.material = mat
		piece.mesh = box
		piece.position = part[1]
		tool.add_child(piece)
		if part[1]!=Vector3.ZERO: holder.set_meta("axe_head",mat)

func animate(model: Node3D, names: Array, loop: bool) -> void:
	if not model.has_meta("clips"): return
	var animator: AnimationPlayer = model.get_meta("clips")
	if model.get_meta("pose","")==names[0]: return
	model.set_meta("pose",names[0])
	for desired in names:
		for clip in animator.get_animation_list():
			if str(clip).to_lower().contains(desired):
				var animation := animator.get_animation(clip)
				animation.loop_mode = Animation.LOOP_LINEAR if loop else Animation.LOOP_NONE
				animator.play(clip,.12)
				return
