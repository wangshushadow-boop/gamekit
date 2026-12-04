extends ColorRect
signal closed
var game_scene
const WORLD="games/nautilus/world.yaml"
const ACTIONS="games/nautilus/templates/combat/actions.yaml"
const WEAPONS="games/nautilus/templates/combat/weapons.yaml"
const INPUT="adapters/godot/nautilus/project/input_behavior.yaml"
const BINDINGS="adapters/godot/nautilus/input_defaults.yaml"
const FEEDBACK="adapters/godot/nautilus/project/combat_feedback.yaml"
const MOVEMENT="adapters/godot/nautilus/project/movement_visual.yaml"
const PAGE_SIZE=50
const Help=preload("res://ui/tuning_help.gd")
var search:=LineEdit.new()
var files:=OptionButton.new()
var fields:=VBoxContainer.new()
var status:=Label.new()
var apply_button:=Button.new()
var save_button:=Button.new()
var previous:=Button.new()
var following:=Button.new()
var pages:=Label.new()
var scroll:=ScrollContainer.new()
var project_root:=""
var catalog:Dictionary={}
var file_tips:Dictionary={}
var matched_rows:Dictionary={}
var documents:Dictionary={}
var session_changes:Dictionary={}
var current:=""
var page:=0

class FieldRow extends HBoxContainer:
	const HOVER_COLOR:=Color(0.42,0.75,1.0,0.23)

	func enable_hover(label:Label,edit:LineEdit)->void:
		# 字段名、间隙和编辑框都属于同一行；直接绘制底色，不额外铺设拦截鼠标的控件。
		mouse_filter=MOUSE_FILTER_PASS
		for control:Control in [self,label,edit]:
			control.mouse_entered.connect(queue_redraw)
			control.mouse_exited.connect(queue_redraw)
			control.mouse_entered.connect(edit.queue_redraw)
			control.mouse_exited.connect(edit.queue_redraw)
		edit.draw.connect(func():
			if pointer_over_row():edit.draw_rect(Rect2(Vector2.ZERO,edit.size),HOVER_COLOR))

	func pointer_over_row()->bool:
		var hovered:=get_viewport().gui_get_hovered_control()
		return hovered==self or (hovered!=null and is_ancestor_of(hovered))

	func _draw()->void:
		if pointer_over_row():draw_rect(Rect2(Vector2.ZERO,size),HOVER_COLOR)

func _ready()->void:
	hide()
	set_anchors_and_offsets_preset(PRESET_FULL_RECT)
	color=Color(.04,.06,.08,.75)
	var shell:=PanelContainer.new()
	add_child(shell)
	shell.set_anchors_and_offsets_preset(PRESET_FULL_RECT)
	shell.anchor_left=.08
	shell.anchor_right=.92
	shell.anchor_top=.06
	shell.anchor_bottom=.94
	var layout:=VBoxContainer.new()
	shell.add_child(layout)
	var bar:=HBoxContainer.new()
	layout.add_child(bar)
	var title:=Label.new()
	title.text="游戏配置"
	title.size_flags_horizontal=SIZE_EXPAND_FILL
	bar.add_child(title)
	var close:=Button.new()
	close.text="关闭（F8）"
	close.pressed.connect(dismiss)
	bar.add_child(close)
	search.placeholder_text="搜索文件名、字段名或说明"
	search.clear_button_enabled=true
	search.text_changed.connect(filter_files)
	layout.add_child(search)
	layout.add_child(files)
	files.item_selected.connect(select_file)
	layout.add_child(scroll)
	scroll.size_flags_vertical=SIZE_EXPAND_FILL
	scroll.add_child(fields)
	fields.size_flags_horizontal=SIZE_EXPAND_FILL
	status.autowrap_mode=TextServer.AUTOWRAP_WORD_SMART
	layout.add_child(status)
	var footer:=HBoxContainer.new()
	layout.add_child(footer)
	for control in [previous,pages,following]:footer.add_child(control)
	previous.text="上一页"
	following.text="下一页"
	previous.pressed.connect(func():page-=1;draw_rows())
	following.pressed.connect(func():page+=1;draw_rows())
	var spacer:=Control.new()
	spacer.size_flags_horizontal=SIZE_EXPAND_FILL
	footer.add_child(spacer)
	apply_button.text="应用"
	apply_button.tooltip_text="将当前文件草稿应用到本次游戏"
	apply_button.pressed.connect(apply_current)
	footer.add_child(apply_button)
	save_button.text="写入"
	save_button.tooltip_text="将当前文件草稿写回 Git 工作区"
	save_button.pressed.connect(write_current)
	footer.add_child(save_button)

func dismiss()->void:
	hide()
	closed.emit()

func group_for(path:String)->String:
	if path==WORLD:return "World"
	if path in [INPUT,BINDINGS] or "/input" in path:return "输入配置"
	if path.begins_with("games/nautilus/templates/"):
		return "游戏模板 / "+path.trim_prefix("games/nautilus/templates/").get_base_dir() if path.get_base_dir()!="games/nautilus/templates" else "宇宙与表现"
	if path.begins_with("modules/"):return "通用模块 / "+path.split("/")[1]
	if path.begins_with("assets/"):return "资源目录"
	if path.begins_with("adapters/threejs/"):return "Three.js"
	return "Godot 与装备表现"

func register(path:String,source:String)->void:
	var group:=group_for(path)
	if not catalog.has(group):catalog[group]={}
	catalog[group][path]=source

func discover(dir:String,prefix:String)->void:
	for name in DirAccess.get_files_at(dir):
		if name.get_extension().to_lower() in ["yaml","yml"]:
			register(prefix.path_join(name),dir.path_join(name))
	for name in DirAccess.get_directories_at(dir):
		if name.begins_with(".") or DirAccess.open(dir).is_link(name):continue
		discover(dir.path_join(name),prefix.path_join(name))

func open_panel()->void:
	if catalog.is_empty():
		project_root=OS.get_environment("GAMEKIT_PROJECT_ROOT")
		if not FileAccess.file_exists(project_root.path_join(WORLD)):
			project_root=""
			var dir:String=game_scene.data_root()
			while dir!=dir.get_base_dir():
				if FileAccess.file_exists(dir.path_join(WORLD)):
					project_root=dir
					break
				dir=dir.get_base_dir()
		register(WORLD,game_scene.data_root().path_join("world.yaml"))
		register(INPUT,"res://input_behavior.yaml")
		register(BINDINGS,"res://input/defaults.yaml")
		register(MOVEMENT,"res://movement_visual.yaml")
		register(FEEDBACK,"res://combat_feedback.yaml")
		if project_root!="":
			for dir in ["games/nautilus","adapters/godot/nautilus","adapters/threejs/nautilus","common","modules","assets"]:
				discover(project_root.path_join(dir),dir)
		else:
			discover(game_scene.data_root().path_join("templates"),"games/nautilus/templates")
			register("games/nautilus/config/gear_visual.yaml","res://gear_visual.yaml")
			register("modules/combat/templates/example.yaml",game_scene.data_root().path_join("combat.yaml"))
		var groups:Array=catalog.keys()
		groups.sort()
		groups.erase("World")
		groups.push_front("World")
		for group in groups:
			var paths:Array=catalog[group].keys()
			paths.sort()
			for path in paths:
				var source:=FileAccess.open(catalog[group][path],FileAccess.READ)
				var summary:=""
				if source:
					var header:=source.get_line().strip_edges()
					if header.begins_with("#"):summary=header.trim_prefix("#").get_slice("；",0).strip_edges()
				file_tips[path]=summary
		filter_files(search.text)
	show()
	move_to_front()
	search.grab_focus()

func document(path:String)->Dictionary:
	if not documents.has(path):
		var source:String=catalog[group_for(path)][path]
		var raw:=FileAccess.get_file_as_string(source).replace("\r\n","\n")
		var parsed:Dictionary=game_scene.game.inspect_yaml(raw)
		var rows:Array=parsed.get("rows",[])
		var lines:=raw.split("\n")
		var notes:=Help.glossary(lines)
		for row in rows:
			var explanation:=Help.field(row,lines,notes)
			row.search_text=str(row.path)+"\n"+explanation
			row.help=explanation+"\n\n字段路径："+str(row.path)+"\n载入值："+str(row.value)
			row.draft=row.value
		documents[path]={"raw":raw,"written":raw,"rows":rows,"error":parsed.get("error","")}
	return documents[path]

func filter_files(text:String,field_index:int=-1)->void:
	var query:=text.strip_edges()
	files.clear()
	matched_rows.clear()
	var selected:=0
	for path:String in file_tips:
		var tip:String=file_tips[path]
		if not query.is_empty() and path.findn(query)<0 and tip.findn(query)<0:
			var matches:Array=[]
			for row in document(path).rows:
				if str(row.search_text).findn(query)>=0:
					matches.append(row)
			if matches.is_empty():continue
			matched_rows[path]=matches
		var index:=files.item_count
		files.add_item(path)
		files.get_popup().set_item_tooltip(index,tip)
		if path==current:selected=index
	files.disabled=files.item_count==0
	if files.disabled:
		current=""
		page=0
		files.tooltip_text=""
		status.text="没有匹配的配置。"
		draw_rows()
	else:
		files.select(selected)
		select_file(selected,field_index)

func select_file(index:int,field_index:int=-1)->void:
	current=files.get_item_text(index)
	files.tooltip_text=files.get_popup().get_item_tooltip(index)
	var doc:=document(current)
	page=floori(float(maxi(0,field_index))/PAGE_SIZE)
	status.text="编辑后点击应用或写入。"
	if not live_file():status.text="此模板在加载或构建时生效；可直接写入仓库。"
	if not search.text.is_empty():status.text+=" 右键字段名可查看完整文件。"
	if doc.error!="":status.text=str(doc.error)
	draw_rows(field_index)

func live_file()->bool:
	return current in [WORLD,ACTIONS,WEAPONS,INPUT,BINDINGS,MOVEMENT,FEEDBACK]

func open_field_file(event:InputEvent,row:Dictionary)->void:
	if event is InputEventMouseButton and event.button_index==MOUSE_BUTTON_RIGHT and event.pressed:
		get_viewport().set_input_as_handled()
		var index:int=documents[current].rows.find(row)
		search.text=""
		filter_files("",index)

func draw_rows(field_index:int=-1)->void:
	for child in fields.get_children():
		fields.remove_child(child)
		child.queue_free()
	scroll.scroll_vertical=0
	var rows:Array=matched_rows.get(current,documents[current].rows) if not current.is_empty() else []
	var last_parent:=""
	var target:LineEdit
	for i in range(page*PAGE_SIZE,mini(rows.size(),(page+1)*PAGE_SIZE)):
		var row:Dictionary=rows[i]
		var full:String=row.path
		var parent:=full.left(full.rfind(".")) if "." in full else ""
		if parent!=last_parent and not parent.is_empty():
			var section:=Label.new()
			section.text=parent
			section.mouse_filter=MOUSE_FILTER_STOP
			section.tooltip_text=Help.format_tip("配置分组 "+parent,"下方字段均属于 "+parent+"。")
			fields.add_child(section)
		last_parent=parent
		var line:=FieldRow.new()
		fields.add_child(line)
		var label:=Help.FieldLabel.new()
		label.text=str(row.path).get_slice(".",str(row.path).count("."))
		label.tooltip_text=row.help
		if not search.text.is_empty():
			label.gui_input.connect(open_field_file.bind(row))
		label.mouse_filter=MOUSE_FILTER_STOP
		label.text_overrun_behavior=TextServer.OVERRUN_TRIM_ELLIPSIS
		label.size_flags_horizontal=SIZE_EXPAND_FILL
		line.add_child(label)
		var edit:=Help.FieldEdit.new()
		edit.custom_minimum_size.x=190
		edit.text=row.draft
		edit.tooltip_text=row.help
		edit.text_changed.connect(func(value):row.draft=value)
		line.add_child(edit)
		line.enable_hover(label,edit)
		if i==field_index:target=edit
	var count:=maxi(1,ceili(float(rows.size())/PAGE_SIZE))
	pages.text="%d / %d"%[page+1,count]
	previous.disabled=page==0
	following.disabled=page+1>=count
	apply_button.disabled=not live_file() or rows.is_empty()
	save_button.disabled=project_root.is_empty() or rows.is_empty()
	if target:
		target.grab_focus()
		# 等容器排版完成后再滚动，确保靠近页尾的字段也可见。
		await get_tree().process_frame
		if is_instance_valid(target) and target.has_focus():scroll.ensure_control_visible(target)

func draft()->String:
	# 偏移基于最初读取的 UTF-8 字节串；依次拼接修改，不重新格式化 YAML。
	var doc:Dictionary=documents[current]
	var bytes:PackedByteArray=doc.raw.to_utf8_buffer()
	var result:=PackedByteArray()
	var pos:=0
	for row in doc.rows:
		if row.value==row.draft:continue
		result.append_array(bytes.slice(pos,row.start))
		result.append_array(str(row.draft).to_utf8_buffer())
		pos=row.end
	result.append_array(bytes.slice(pos))
	return result.get_string_from_utf8()

# 领域编号与 C ABI 一致；武器配置使用独立事务。
func tuning_domain(path:String)->int:
	return 2 if path==WEAPONS else (1 if path==ACTIONS else 0)

func validate(content:String)->bool:
	var parsed:Dictionary=game_scene.game.inspect_yaml(content)
	if not parsed.has("rows"):
		status.text="YAML 无效："+str(parsed.get("error",""))
		return false
	# 此面板编辑原字段的值，不在值中插入新的配置结构。
	var original:Array=documents[current].rows
	if parsed.rows.size()!=original.size():
		status.text="值格式无效，请保留原字段结构。"
		return false
	for i in original.size():
		var old:String=original[i].value
		var value:String=original[i].draft
		if old.is_valid_float() and (not value.is_valid_float() or not is_finite(value.to_float())):
			status.text="需要有限数值："+str(original[i].path)
			return false
		if old in ["true","false"] and value not in ["true","false"]:
			status.text="需要 true 或 false："+str(original[i].path)
			return false
		if parsed.rows[i].path!=original[i].path:
			status.text="字段结构改变："+str(original[i].path)
			return false
	if current in [WORLD,ACTIONS,WEAPONS] and game_scene.game.apply_tuning(tuning_domain(current),content,true)!=0:
		status.text="配置校验失败，请检查取值及关联参数。"
		return false
	var raw:String=documents[current].raw
	while raw.strip_edges().begins_with("#"):
		raw=raw.strip_edges().substr(raw.strip_edges().find("\n")+1)
	if raw.strip_edges().begins_with("{") or raw.strip_edges().begins_with("["):
		var data:Variant=game_scene.bindings.parse(content)
		if data==null:
			status.text="此文件要求 JSON 兼容的 YAML 值。"
			return false
		if current==BINDINGS:
			if binding_keys(data).is_empty():
				status.text="按键无效、重复或缺少动作。"
				return false
	return true

func binding_keys(data:Variant)->Dictionary:
	var keys:Dictionary={}
	if not data is Dictionary:return keys
	for key in data:
		if not data[key] is Dictionary or not data[key].get("keys") is Array:return {}
		keys[key]=data[key].keys
	return keys if game_scene.bindings.valid(keys) else {}

func apply_current()->void:
	var content:=draft()
	if not validate(content):return
	if current in [WORLD,ACTIONS,WEAPONS]:
		if game_scene.game.apply_tuning(tuning_domain(current),content)!=0:
			status.text="当前动作尚未结束，请稍后再应用。"
			return
		session_changes[current]=content
	elif current==BINDINGS:
		var data:Dictionary=game_scene.bindings.parse(content)
		game_scene.bindings.current=binding_keys(data)
		game_scene.bindings.apply()
	else:
		if not apply_adapter(content):return
	status.text="已应用到当前游戏："+current
	if current==WORLD:status.text+="（创建期字段需重新创建对应实例）"

func write_current()->void:
	if project_root.is_empty():return
	var content:=draft()
	if not validate(content):return
	if current in [INPUT,MOVEMENT,FEEDBACK] and not apply_adapter(content,true):return
	var path:=project_root.path_join(current)
	var old:=FileAccess.get_file_as_string(path)
	if not FileAccess.file_exists(path) or old.replace("\r\n","\n")!=documents[current].written:
		status.text="项目文件已变更，请核对："+path
		return
	if content==documents[current].written:
		status.text="当前文件没有待写入的修改。"
		return
	var temp:=path+".tmp-"+str(OS.get_process_id())
	var file:=FileAccess.open(temp,FileAccess.WRITE)
	if file:
		var ok:=file.store_string(content.replace("\n","\r\n") if "\r\n" in old else content)
		file.flush()
		ok=ok and file.get_error()==OK
		file.close()
		if ok and DirAccess.rename_absolute(temp,path)==OK:
			documents[current].written=content
			status.text="已写入仓库："+current
			return
		DirAccess.remove_absolute(temp)
	status.text="写入失败："+path

func reapply()->void:
	for path in session_changes:
		if game_scene.game.apply_tuning(tuning_domain(path),session_changes[path])!=0:push_error("无法恢复调参："+str(path))

func apply_adapter(content:String,validate_only:bool=false)->bool:
	var data:Dictionary=game_scene.bindings.parse(content)
	status.text="配置值无效，请检查字段类型、范围和关联参数。"
	for row in documents[current].rows:
		var original:String=row.value
		if original.is_valid_float() and (not str(row.draft).is_valid_float() or not is_finite(str(row.draft).to_float())):return false
	if current==INPUT:
		if data.lock_range_m<=0 or data.double_tap_window_s<.05 or data.double_tap_window_s>1:return false
		if not validate_only:
			game_scene.gestures.double_tap_window_ms=roundi(data.double_tap_window_s*1000)
			game_scene.view.lock_range_m=data.lock_range_m
	elif current==MOVEMENT:
		if not data.jump_prepare_clip is String or data.jump_prepare_blend_speed<=0:return false
		for key in ["jump_prepare_sample_phase","jump_prepare_idle_weight","jump_prepare_move_weight"]:
			if data[key]<0 or data[key]>1:return false
		if data.roll_turn_in_phase<=0 or data.roll_turn_out_phase>=1 or data.roll_turn_in_phase>=data.roll_turn_out_phase:return false
		var actor:Node3D=game_scene.view.actors[0]
		var skeleton:Skeleton3D=actor.get_meta("weapon_skeleton")
		var modifier=preload("res://jump_preparation.gd").new()
		if not modifier.configure(skeleton,actor.get_meta("clips"),data):
			modifier.free()
			return false
		if validate_only:modifier.free()
		else:
			if is_instance_valid(game_scene.view.jump_prepare):
				game_scene.view.jump_prepare.free()
			skeleton.add_child(modifier)
			game_scene.view.jump_prepare=modifier
			game_scene.view.movement_visual=data
	else:
		if not data.debug_enabled is bool:return false
		for key in ["sword_blade","axe_blade","tool_blade"]:
			if not data[key] is Array or data[key].size()!=2:return false
			for point in data[key]:
				if not valid_vector(point):return false
		if not valid_vector(data.shield_half_extents_m):return false
		for key in data:
			if data[key] is float and key!="impact_volume_db" and data[key]<=0:return false
		for key in ["debug_sample_limit","sweep_substeps","trail_max_samples","particle_count","max_effects_per_update"]:
			if data[key]!=floor(data[key]):return false
		if data.debug_sample_limit<8 or data.debug_sample_limit>512 or data.sweep_substeps>8:return false
		if data.trail_max_samples<2 or data.trail_max_samples>64:return false
		for phase in data.clip_contact_phases.values():
			if phase<=0 or phase>=1:return false
		for extent in data.shield_half_extents_m:
			if extent<=0:return false
		if not validate_only:
			game_scene.view.feedback.config=data
			game_scene.view.set_combat_debug(data.debug_enabled)
	return true

func valid_vector(value:Variant)->bool:
	if not value is Array or value.size()!=3:return false
	for axis in value:
		if not (axis is int or axis is float) or not is_finite(float(axis)):return false
	return true
