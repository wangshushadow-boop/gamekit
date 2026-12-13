extends Window
var game_scene
var network_client:=false
var shared_files:Dictionary={}
var queued_files:Dictionary={}
var can_edit_shared:=false
var connected:=false
var request:=0
var requested_file:=""
const WORLD="games/nautilus/world.yaml"
const ACTIONS="games/nautilus/config/combat/actions.yaml"
const WEAPONS="games/nautilus/config/combat/weapons.yaml"
const GEOMETRY="games/nautilus/config/combat/geometry.yaml"
const INPUT="engines/godot/nautilus/project/input_behavior.yaml"
const BINDINGS="engines/godot/nautilus/input_defaults.yaml"
const FEEDBACK="engines/godot/nautilus/project/combat_feedback.yaml"
const MOVEMENT="engines/godot/nautilus/project/movement_visual.yaml"
const DATA=preload("res://ui/tuning_data.gd")
const RENDER="engines/godot/nautilus/project/render_performance.yaml"
const GEAR="games/nautilus/config/gear_visual.yaml"
const COMBAT="modules/battle/combat/templates/example.yaml"
const PRESENTATION="games/nautilus/config/presentation/catalog.yaml"
const GRIP_FIELD="bindings.player.rig.grip_quaternion["
const NumberDrag=preload("res://ui/number_drag.gd")
const NEXT_HOME="user://nautilus-new-home-defaults.json"
var base_overrides:Dictionary={}
var session_root:DirAccess
const PAGE_SIZE=50
const Help=preload("res://ui/tuning_help.gd")
var search:=LineEdit.new()
var files:=OptionButton.new()
var fields:=VBoxContainer.new()
var status:=Label.new()
var reset_button:=Button.new()
var edit_timer:=Timer.new()
var save_button:=Button.new()
var previous:=Button.new()
var following:=Button.new()
var pages:=Label.new()
var scroll:=ScrollContainer.new()
var project_root:=""
var catalog:Dictionary={}
var file_tips:Dictionary={}
var search_rows:Array=[]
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

func _init()->void:
	visible=false
	title="Nautilus · 游戏配置"
	force_native=true
	transient=true
	disable_3d=true
	gui_embed_subwindows=true
	min_size=Vector2i(420,320)
	# 按同一比例绘制文字和控件，较长的一边留给列表显示更多内容。
	content_scale_size=Vector2i(600,450)
	content_scale_mode=Window.CONTENT_SCALE_MODE_CANVAS_ITEMS
	content_scale_aspect=Window.CONTENT_SCALE_ASPECT_EXPAND

func _ready()->void:
	edit_timer.one_shot=true
	edit_timer.wait_time=0.22
	add_child(edit_timer)
	edit_timer.timeout.connect(apply_current)
	focus_exited.connect(flush_edits)
	visibility_changed.connect(flush_edits)
	close_requested.connect(hide)
	window_input.connect(on_window_input)
	var shell:=PanelContainer.new()
	add_child(shell)
	shell.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
	var layout:=VBoxContainer.new()
	shell.add_child(layout)
	search.placeholder_text="搜索文件名、字段名、字段值或说明"
	search.clear_button_enabled=true
	search.text_changed.connect(filter_files)
	layout.add_child(search)
	files.fit_to_longest_item=false
	files.text_overrun_behavior=TextServer.OVERRUN_TRIM_ELLIPSIS
	layout.add_child(files)
	files.item_selected.connect(select_file)
	layout.add_child(scroll)
	scroll.size_flags_vertical=Control.SIZE_EXPAND_FILL
	scroll.add_child(fields)
	fields.size_flags_horizontal=Control.SIZE_EXPAND_FILL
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
	spacer.size_flags_horizontal=Control.SIZE_EXPAND_FILL
	footer.add_child(spacer)
	reset_button.text="重置"
	reset_button.tooltip_text="恢复当前整个文件的随包默认值，包括搜索未显示的字段"
	reset_button.pressed.connect(reset_current)
	footer.add_child(reset_button)
	save_button.text="写入"
	save_button.tooltip_text="将当前文件草稿写回 Git 工作区"
	save_button.pressed.connect(write_current)
	footer.add_child(save_button)

func on_window_input(event:InputEvent)->void:
	if event is InputEventKey and event.pressed and not event.echo and event.physical_keycode in [KEY_F8,KEY_ESCAPE]:
		set_input_as_handled()
		hide()

func place_beside_game()->void:
	var main_window:Window=game_scene.get_window()
	var area:=DisplayServer.screen_get_usable_rect(main_window.current_screen)
	if not area.has_area():return
	size=game_scene.window_layout.saved_size("tuning",Vector2i(600,720),min_size,area.size-Vector2i(24,64))
	var x:=main_window.position.x+main_window.size.x+8
	if x+size.x>area.end.x:x=main_window.position.x-size.x-8
	if x<area.position.x:x=area.end.x-size.x-8
	position=Vector2i(x,clampi(main_window.position.y,area.position.y+32,area.end.y-size.y-8))
	game_scene.window_layout.track(self,"tuning")

func is_game_config(path:String)->bool:
	return path.begins_with("games/nautilus/config/") and path.get_base_dir()!="games/nautilus/config"

func group_for(path:String)->String:
	if path==WORLD:return "World"
	if path in [INPUT,BINDINGS] or "/input" in path:return "输入配置"
	if is_game_config(path):
		return "游戏配置 / "+path.trim_prefix("games/nautilus/config/").get_base_dir()
	if path==COMBAT:return "游戏配置 / combat"
	return "Godot 与装备表现"

func register(path:String,source:String)->void:
	var group:=group_for(path)
	if not catalog.has(group):catalog[group]={}
	catalog[group][path]=source

func discover(dir:String,prefix:String)->void:
	for name in DirAccess.get_files_at(dir):
		var path:=prefix.path_join(name)
		if is_game_config(path) and name.get_extension().to_lower() in ["yaml","yml"]:
			register(path,dir.path_join(name))
	for name in DirAccess.get_directories_at(dir):
		if name.begins_with(".") or DirAccess.open(dir).is_link(name):continue
		discover(dir.path_join(name),prefix.path_join(name))

func build_catalog()->void:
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
		register(RENDER,"res://render_performance.yaml")
		register(GEAR,"res://gear_visual.yaml")
		register(COMBAT,game_scene.data_root().path_join("combat.yaml"))
		discover(game_scene.data_root().path_join("config"),"games/nautilus/config")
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
func open_panel()->void:
	if not has_meta("placed"):
		place_beside_game()
		set_meta("placed",true)
	build_catalog()
	filter_files(search.text)
	show()
	grab_focus()
	search.grab_focus()

func describe(raw:String,written:String)->Dictionary:
	var parsed:Dictionary=game_scene.game.inspect_yaml(raw)
	var rows:Array=parsed.get("rows",[])
	var lines:=raw.split("\n")
	var notes:=Help.glossary(lines)
	for row in rows:
		var explanation:=Help.field(row,lines,notes)
		row.search_text=str(row.path)+"\n"+explanation
		row.help=explanation+"\n\n字段路径："+str(row.path)+"\n载入值："+str(row.value)
		row.draft=row.value
	return {"raw":raw,"written":written,"rows":rows,"notes":notes,"error":parsed.get("error","")}

func document(path:String)->Dictionary:
	if not documents.has(path):
		var source:String=catalog[group_for(path)][path]
		var raw:=FileAccess.get_file_as_string(source).replace("\r\n","\n")
		var written:=raw
		var key:=native_path(path)
		if not network_client:
			raw=session_changes.get(path,base_overrides.get(key,raw)) if game_scene.ready_to_play else next_defaults(key=="world.yaml").get(key,raw)
		documents[path]=describe(shared_files.get(path,raw),written)
		documents[path].defaults=written
	return documents[path]

func wire_path(path:String)->String:
	if path==PRESENTATION:return path.trim_prefix("games/nautilus/")
	var native:=native_path(path)
	return path.get_file() if native.is_empty() else native

func sync_rules(values:Dictionary,is_owner:bool,ack:int,error:String)->bool:
	build_catalog()
	var first:=not connected
	connected=true
	can_edit_shared=is_owner
	var confirmed:=request!=0 and request==ack
	var received:Dictionary={}
	var overrides:Dictionary={}
	for path:String in file_tips:
		var key:=wire_path(path)
		if values.has(key):
			received[path]=str(values[key]).hex_decode().get_string_from_utf8().replace("\r\n","\n")
		if native_path(path)!="" and (received.has(path) or shared_files.has(path)):
			overrides[key]=received.get(path,shared_files.get(path))
	var selected:=current
	# 目录要与本地规则实例同寿命。部分加载器保留根路径，随后仍会读取关联模板。
	if session_root:
		for path:String in received:
			var key:=native_path(path)
			if key.is_empty():continue
			var output:=FileAccess.open(session_root.get_current_dir().path_join(key),FileAccess.WRITE)
			if not output or not output.store_string(received[path]):return false
	for path:String in received:
		var content:String=received[path]
		var baseline:=FileAccess.get_file_as_string(catalog[group_for(path)][path]).replace("\r\n","\n")
		if content!=shared_files.get(path,baseline):
			current=path
			var previous=documents.get(path)
			documents[path]=describe(content,baseline)
			documents[path].defaults=baseline
			var applied:=true
			var key:=native_path(path)
			if not key.is_empty():
				if key!="config/runtime/network_interest.yaml":
					if not session_root:session_root=DATA.stage(game_scene.data_root(),overrides)
					applied=session_root!=null and game_scene.game.apply_rules(session_root.get_current_dir(),key,false)==0
					if not applied:status.text=game_scene.game.tuning_error()
					if applied and path==GEOMETRY:game_scene.view.apply_combat_geometry(game_scene.bindings.parse(content))
					if applied and key=="config/runtime/lod.yaml":game_scene.view.animation_budget.configure(game_scene.game.lod().animation)
			else:
				var template:Dictionary=game_scene.game.inspect_yaml(baseline)
				var rows:Array=documents[path].rows
				applied=template.has("rows") and rows.size()==template.rows.size()
				if applied:
					for i in rows.size():
						if rows[i].path!=template.rows[i].path:
							applied=false
							break
				applied=applied and validate(content) and apply_client_file(content)
			if previous!=null:documents[path]=previous
			else:documents.erase(path)
			current=selected
			if not applied:return false
		shared_files[path]=content
	if confirmed and not error.is_empty():
		received[requested_file]=shared_files.get(requested_file,FileAccess.get_file_as_string(catalog[group_for(requested_file)][requested_file]))
	for path:String in received:
		if not documents.has(path) or queued_files.has(path) or (current==path and not edit_timer.is_stopped()):continue
		var updated:Dictionary=game_scene.game.inspect_yaml(received[path])
		var fields_by_path:Dictionary={}
		for field in updated.get("rows",[]):fields_by_path[field.path]=field.value
		for row in documents[path].rows:
			if not fields_by_path.has(row.path):continue
			row.draft=fields_by_path[row.path]
			var editor:LineEdit=row.editor.get_ref() if row.has("editor") else null
			if is_instance_valid(editor) and editor.text!=row.draft:editor.text=row.draft
	if first and visible:filter_files(search.text)
	if confirmed:
		request=0
		status.text="已同步到当前世界；创建参数在生成时使用。" if error.is_empty() else "服务端保留原值："+error
		send_next_file()
	return true

func clear_rules()->void:
	edit_timer.stop()
	queued_files.clear()
	shared_files.clear()
	documents.clear()
	request=0
	connected=false
	can_edit_shared=false
	if visible:filter_files(search.text)

func send_next_file()->void:
	if request or queued_files.is_empty() or not can_edit_shared:return
	requested_file=queued_files.keys()[0]
	var content:String=queued_files[requested_file]
	queued_files.erase(requested_file)
	request=game_scene.sequence+1
	game_scene.send("T",wire_path(requested_file)+" "+content.to_utf8_buffer().hex_encode())

func filter_files(text:String,field_index:int=-1)->void:
	flush_edits()
	var query:=text.strip_edges()
	files.clear()
	search_rows.clear()
	var selected:=0
	for path:String in file_tips:
		var tip:String=file_tips[path]
		if not query.is_empty():
			var whole_file:=path.findn(query)>=0 or tip.findn(query)>=0
			var first:=search_rows.size()
			for row in document(path).rows:
				if whole_file or str(row.search_text).findn(query)>=0 or str(row.draft).findn(query)>=0:
					search_rows.append({"file":files.item_count,"row":row})
			if search_rows.size()==first:continue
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
		select_file(selected if query.is_empty() else 0,field_index)

func activate_file(index:int)->void:
	flush_edits()
	files.select(index)
	current=files.get_item_text(index)
	files.tooltip_text=files.get_popup().get_item_tooltip(index)
	var doc:=document(current)
	save_button.disabled=project_root.is_empty() or doc.rows.is_empty() or (not game_scene.ready_to_play and current==MOVEMENT)
	status.text="有效修改自动生效。「重置」恢复当前文件默认值，「写入」保存到项目。"
	if current==PRESENTATION:status.text="模型尺寸、朝向和握点可在当前场景应用。导入新素材和烘焙动画需要构建资源。"
	if not game_scene.ready_to_play:status.text="在开始菜单应用业务配置，将用于新家园。"
	if not search_rows.is_empty():status.text="按文件分组显示。重置和写入仅作用于上方选中的文件。右键字段名查看完整文件。"
	if network_client:status.text=network_hint()
	if doc.error!="":status.text=str(doc.error)

func select_file(index:int,field_index:int=-1)->void:
	activate_file(index)
	if not search_rows.is_empty() and index>0:
		field_index=search_rows.find_custom(func(entry):return entry.file==index)
	page=floori(float(maxi(0,field_index))/PAGE_SIZE)
	draw_rows(field_index)

func live_file()->bool:
	if network_client:return connected or current in [INPUT,BINDINGS,FEEDBACK]
	return not current.is_empty() and (game_scene.ready_to_play or native_path(current)!="")

func network_hint()->String:
	if connected:return "房主修改后同步到当前世界。生成类配置在新实例上使用。"
	if live_file():return "修改在本机实时生效。"
	if project_root.is_empty():return "当前显示本机随包配置。请在项目中修改，再重新构建。"
	if native_path(current)!="":return "点「写入」保存到本机项目。服务端在启动时加载世界配置，已有存档可覆盖默认值。"
	return "点「写入」保存到本机项目，更新并重启客户端后加载。"

func native_path(path:String)->String:
	if path==COMBAT:return "combat.yaml"
	if path==WORLD or (is_game_config(path) and path!=PRESENTATION):
		return path.trim_prefix("games/nautilus/")
	return ""

func definition_file(key:String)->bool:
	return key.begins_with("config/items/definitions/") or key.begins_with("config/actors/characters/") or key.begins_with("config/items/equipment/")

func prepare_start(overrides:Dictionary,applied:Dictionary={})->String:
	# 保存生成、角色和物品定义的基线，项目重建后原存档仍能复原自己的星图和背包。
	overrides=overrides.duplicate()
	var base:String=game_scene.data_root()
	for key:String in ["world.yaml","config/world/universe.yaml","config/world/spawns.yaml"]:
		if not overrides.has(key):overrides[key]=FileAccess.get_file_as_string(base.path_join(key))
	for folder:String in ["config/world/planet","config/items/definitions","config/items/equipment","config/actors/characters"]:
		for name in DirAccess.get_files_at(base.path_join(folder)):
			var key:=folder.path_join(name)
			if name.ends_with(".yaml") and not overrides.has(key):overrides[key]=FileAccess.get_file_as_string(base.path_join(key))
	var staged:DirAccess
	if not overrides.is_empty():
		staged=DATA.stage(game_scene.data_root(),overrides)
		if not staged:return ""
	session_root=staged
	base_overrides=overrides.duplicate()
	session_changes.clear()
	edit_timer.stop()
	for key:String in applied:
		if is_generation_file(key):session_changes["games/nautilus/"+key]=applied[key]
	documents.clear()
	if visible:filter_files.call_deferred(search.text)
	return staged.get_current_dir() if staged else game_scene.data_root()

func next_defaults(include_world:bool=true)->Dictionary:
	if not FileAccess.file_exists(NEXT_HOME):return {}
	var values:Variant=JSON.parse_string(FileAccess.get_file_as_string(NEXT_HOME))
	if not values is Dictionary:return {}
	# world 是平铺字段表。只覆盖当前模板中的同名值，保留新增字段和最新说明。
	if include_world and values.has("world.yaml"):
		var raw:=FileAccess.get_file_as_string(game_scene.data_root().path_join("world.yaml")).replace("\r\n","\n")
		var saved:Dictionary=game_scene.game.inspect_yaml(values["world.yaml"])
		var template:Dictionary=game_scene.game.inspect_yaml(raw)
		if saved.get("error","")=="" and template.get("error","")=="":
			var fields:Dictionary={}
			for row in saved.rows:fields[row.path]=row.value
			for row in template.rows:row.draft=fields.get(row.path,row.value)
			values["world.yaml"]=render_draft({"raw":raw,"rows":template.rows})
	return values

func save_defaults(values:Dictionary)->bool:
	var file:=FileAccess.open(NEXT_HOME+".tmp",FileAccess.WRITE)
	if not file or not file.store_string(JSON.stringify(values)):return false
	file.flush()
	var ok:=file.get_error()==OK
	file.close()
	return ok and DirAccess.rename_absolute(NEXT_HOME+".tmp",NEXT_HOME)==OK

func apply_native(content:String,validate_only:bool=false)->bool:
	var key:=native_path(current)
	var in_world:bool=game_scene.ready_to_play and not network_client
	var defaults:Dictionary={} if network_client else next_defaults()
	defaults[key]=content
	var overrides:=base_overrides.duplicate() if in_world else defaults.duplicate()
	overrides[key]=content
	var staged:=DATA.stage(game_scene.data_root(),overrides)
	if not staged:
		status.text="无法准备临时配置目录。"
		return false
	var root:=staged.get_current_dir()
	var result:int
	if not in_world:
		var probe:=NautilusBridge.new()
		result=probe.start(root,42,1,1,true)
	else:
		result=game_scene.game.apply_rules(root,key,validate_only)
	if result!=0:
		status.text=("应用失败："+str(game_scene.game.tuning_error())) if in_world else "创建参数无法通过新家园加载器校验，请检查参数与引用。"
		return false
	if validate_only:return true
	if in_world and key=="config/items/equipment/catalog.yaml" and game_scene.game.set_pose_sampler(game_scene.view.sample_combat_pose)!=0:
		var previous_root:String=session_root.get_current_dir() if session_root else game_scene.data_root()
		game_scene.game.apply_rules(previous_root,key)
		status.text="装备外观与角色的实际武器挂点不匹配，已恢复当前目录。"
		return false
	if in_world:
		session_changes[current]=content
		if not is_generation_file(key):
			base_overrides[key]=content
			session_root=staged
		if current==GEOMETRY:game_scene.view.apply_combat_geometry(game_scene.bindings.parse(content))
		if key=="config/runtime/lod.yaml":game_scene.view.animation_budget.configure(game_scene.game.lod().animation)
	if not in_world or current==WORLD or key=="config/world/universe.yaml" or definition_file(key) or key.begins_with("config/world/planet/") or key=="config/world/spawns.yaml":
		if not save_defaults(defaults):
			status.text="本次会话已接受配置，但无法保存新家园默认值。" if in_world else "无法保存新家园默认值。"
			return false
	return true

func open_field_file(event:InputEvent,row:Dictionary,file_index:int)->void:
	if event is InputEventMouseButton and event.button_index==MOUSE_BUTTON_RIGHT and event.pressed:
		get_viewport().set_input_as_handled()
		activate_file(file_index)
		var index:int=documents[current].rows.find(row)
		search.text=""
		filter_files("",index)

func preview_grip(rows:Array)->void:
	if not game_scene.ready_to_play or rows.size()!=4:return
	var q:Array[float]=[]
	for row:Dictionary in rows:
		var raw:String=row.draft
		if not raw.is_valid_float() or not is_finite(raw.to_float()):
			status.text="请输入四个有限数。当前保留上一次有效握姿。"
			return
		q.append(raw.to_float())
	if not q.any(func(component):return component!=0):
		status.text="四元数不能全为零。当前保留上一次有效握姿。"
		return
	game_scene.view.art.entries.player.rig.grip_quaternion=q
	game_scene.view.art.update_grip(get_tree(),"player")
	game_scene.view.weapon_sweep.clear_debug()
	status.text="握姿已实时更新。点「写入」可保存到项目。"

func flush_edits()->void:
	if edit_timer.is_stopped():return
	edit_timer.stop()
	apply_current()

func edit_field(value:String,row:Dictionary,grip_rows:Array,drag:NumberDrag=null)->void:
	row.draft=value
	if not live_file():
		status.text="已编辑。点「写入」保存到本机项目。" if network_client else "已编辑。进入游戏后可调整此配置，或点「写入」保存到项目。"
		return
	if not connected and current==PRESENTATION and str(row.path).begins_with(GRIP_FIELD):
		preview_grip(grip_rows)
		return
	# 拖动期间按固定间隔应用，连续的鼠标事件不会推迟预览。
	if not drag or not drag.dragging or edit_timer.is_stopped():edit_timer.start()

func draw_rows(field_index:int=-1)->void:
	for child in fields.get_children():
		fields.remove_child(child)
		child.queue_free()
	scroll.scroll_vertical=0
	var searching:=not search_rows.is_empty()
	var rows:Array=search_rows if searching else (documents[current].rows if not current.is_empty() else [])
	var grip_rows:Array=[]
	var last_file:=""
	var last_parent:=""
	var weapon_hint:=""
	var target:LineEdit
	for i in range(page*PAGE_SIZE,mini(rows.size(),(page+1)*PAGE_SIZE)):
		var file_index:int=rows[i].file if searching else files.selected
		var path:=files.get_item_text(file_index)
		var row:Dictionary=rows[i].row if searching else rows[i]
		if path!=last_file:
			if searching:
				if last_file.is_empty() and field_index<0 and current!=path:activate_file(file_index)
				fields.add_child(HSeparator.new())
				var heading:=Label.new()
				heading.text=path
				heading.modulate=Color("8fd3ff")
				heading.autowrap_mode=TextServer.AUTOWRAP_WORD_SMART
				fields.add_child(heading)
			last_file=path
			last_parent=""
			weapon_hint=""
			grip_rows=documents[path].rows.filter(func(entry):return str(entry.path).begins_with(GRIP_FIELD)) if path==PRESENTATION else []
		var full:String=row.path
		var depth:=full.count(".")
		var parent:=full.left(full.rfind(".")) if "." in full else ""
		if parent!=last_parent and not parent.is_empty():
			var section:=Help.FieldLabel.new()
			section.text=" ".repeat(depth-1)+parent
			weapon_hint=""
			if path==WEAPONS and parent.begins_with("weapons["):
				# 搜索结果可能没有 item_id，从完整列表按装备标识读取中文名称。
				var item_tip:=Help.group(parent.get_slice(".",0),documents[path].rows,documents[path].notes)
				weapon_hint=parent.get_slice(".",0)+" · "+item_tip.get_slice("\n",1)+"\n\n"
			section.mouse_filter=Control.MOUSE_FILTER_STOP
			section.mouse_entered.connect(func():
				var doc:Dictionary=documents[path]
				section.tooltip_text=weapon_hint+Help.group(parent,doc.rows,doc.notes))
			fields.add_child(section)
		last_parent=parent
		var line:=FieldRow.new()
		fields.add_child(line)
		var label:=Help.FieldLabel.new()
		label.text=" ".repeat(depth)+full.get_slice(".",depth)
		label.tooltip_text=(weapon_hint if not parent.is_empty() else "")+row.help
		if not search.text.is_empty():
			label.gui_input.connect(open_field_file.bind(row,file_index))
		label.mouse_filter=Control.MOUSE_FILTER_STOP
		label.text_overrun_behavior=TextServer.OVERRUN_TRIM_ELLIPSIS
		label.size_flags_horizontal=Control.SIZE_EXPAND_FILL
		line.add_child(label)
		var edit:=Help.FieldEdit.new()
		row.editor=weakref(edit)
		if connected:edit.editable=can_edit_shared
		edit.custom_minimum_size.x=190
		edit.text=row.draft
		edit.tooltip_text=label.tooltip_text
		var drag:NumberDrag
		if edit.editable and NumberDrag.supports(row.key,row.value):
			drag=NumberDrag.new()
			drag.configure(row.key,edit,line,str(row.value).begins_with("["))
			drag.released_value.connect(flush_edits)
			edit.custom_minimum_size.x=130
		if searching:
			edit.focus_entered.connect(func():
				if current!=path:activate_file(file_index))
		edit.text_changed.connect(func(value:String):
			# 拖动数值不一定取得焦点，先应用上一文件的待处理修改。
			if current!=path:activate_file(file_index)
			edit_field(value,row,grip_rows,drag))
		line.add_child(edit)
		line.enable_hover(label,edit)
		if i==field_index:target=edit
	var count:=maxi(1,ceili(float(rows.size())/PAGE_SIZE))
	pages.text="%d / %d"%[page+1,count]
	previous.disabled=page==0
	following.disabled=page+1>=count
	reset_button.disabled=rows.is_empty() or (connected and not can_edit_shared)
	save_button.disabled=project_root.is_empty() or rows.is_empty() or (not game_scene.ready_to_play and current==MOVEMENT)
	if target:
		target.grab_focus()
		# 等容器排版完成后再滚动，确保靠近页尾的字段也可见。
		await get_tree().process_frame
		if is_instance_valid(target) and target.has_focus():scroll.ensure_control_visible(target)

func draft()->String:
	return render_draft(documents[current])

static func render_draft(doc:Dictionary)->String:
	# 偏移基于最初读取的 UTF-8 字节串；依次拼接修改，不重新格式化 YAML。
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
	var raw:=""
	for line in str(documents[current].raw).split("\n"):
		if not line.strip_edges().is_empty() and not line.strip_edges().begins_with("#"):
			raw=line.strip_edges()
			break
	if raw.strip_edges().begins_with("{") or raw.strip_edges().begins_with("["):
		var data:Variant=game_scene.bindings.parse(content)
		if data==null:
			status.text="此文件要求 JSON 兼容的 YAML 值。"
			return false
		if current==PRESENTATION:
			for row:Dictionary in data.bindings.values():
				if not row.has("rig"):continue
				var q:Variant=row.rig.get("grip_quaternion")
				if not valid_vector(q,4) or not q.any(func(component):return component!=0):
					status.text="握柄四元数需要 x、y、z、w 四个有限数，且不能全为零。"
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
		if not data[key] is Dictionary or not data[key].get("keys") is Array or not data[key].get("label") is String:return {}
		keys[key]=data[key].keys
	return keys if game_scene.bindings.valid(keys) else {}

func apply_current()->bool:
	var content:=draft()
	if not validate(content):return false
	if connected:
		if not can_edit_shared:return false
		if content.to_utf8_buffer().size()>98304:
			status.text="配置超过单文件同步上限。"
			return false
		if native_path(current)=="" and current!=BINDINGS and not apply_adapter(content,true):return false
		queued_files[current]=content
		status.text="等待服务端确认。"
		send_next_file()
		return true
	if native_path(current)!="":
		if not apply_native(content):return false
	elif not apply_client_file(content):return false
	status.text="已应用到本机。" if network_client else "配置已应用。"
	return true

func apply_client_file(content:String)->bool:
	if current==BINDINGS:
		var data:Dictionary=game_scene.bindings.parse(content)
		game_scene.bindings.current=binding_keys(data)
		game_scene.bindings.defaults=game_scene.bindings.current.duplicate(true)
		for action in data:game_scene.bindings.labels[action]=data[action].label
		game_scene.bindings.apply()
	else:
		if not apply_adapter(content):return false
	return true

func reset_current()->void:
	if current.is_empty():return
	edit_timer.stop()
	var before:Dictionary=documents[current]
	var reset:=describe(before.defaults,before.written)
	reset.defaults=before.defaults
	documents[current]=reset
	# 重置走同一条校验与应用路径，失败时保留当前编辑内容。
	if live_file() and not apply_current():
		documents[current]=before
		return
	var old_path:=current
	var old_page:=page
	filter_files(search.text)
	if not search_rows.is_empty():
		for index in files.item_count:
			if files.get_item_text(index)==old_path:
				select_file(index)
				break
	elif current==old_path:
		page=mini(old_page,maxi(0,ceili(float(reset.rows.size())/PAGE_SIZE)-1))
		draw_rows()
	status.text="已恢复当前文件的随包默认值："+old_path

func write_current()->void:
	flush_edits()
	if project_root.is_empty():return
	var content:=draft()
	if not validate(content):return
	if native_path(current)!="" and not apply_native(content,true):return
	if current in [INPUT,MOVEMENT,FEEDBACK,GEAR,RENDER] and not apply_adapter(content,true):return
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

func is_generation_file(key:String)->bool:
	return key in ["world.yaml","config/world/universe.yaml","config/world/spawns.yaml"] or key.begins_with("config/world/planet/")

func save_config()->Dictionary:
	var creation:Dictionary={}
	for path:String in session_changes:
		var key:=native_path(path)
		if is_generation_file(key):creation[key]=session_changes[path]
	return {"base":base_overrides,"creation":creation}

func reapply()->void:
	# 世界参数中的非生成字段属于活动 Game；场景跳转后以原有玩家和星球状态再应用。
	if session_changes.has(WORLD) and game_scene.game.apply_tuning(0,session_changes[WORLD])!=0:
		push_error("无法恢复世界调参")
	var universe_path:="games/nautilus/config/world/universe.yaml"
	if session_changes.has(universe_path):
		var overrides:=base_overrides.duplicate()
		overrides[native_path(universe_path)]=session_changes[universe_path]
		var staged:=DATA.stage(game_scene.data_root(),overrides)
		if not staged or game_scene.game.apply_rules(staged.get_current_dir(),native_path(universe_path))!=0:
			push_error("无法恢复所有权规则")
	if base_overrides.has(native_path(GEOMETRY)):
		game_scene.view.apply_combat_geometry(game_scene.bindings.parse(base_overrides[native_path(GEOMETRY)]))

func apply_adapter(content:String,validate_only:bool=false)->bool:
	var data:Variant=game_scene.bindings.parse(content)
	status.text="配置值无效，请检查字段类型、范围和关联参数。"
	for row in documents[current].rows:
		var original:String=row.value
		if original.is_valid_float() and (not str(row.draft).is_valid_float() or not is_finite(str(row.draft).to_float())):return false
	if current==INPUT:
		if data.camera_look_up_deg<0 or data.camera_look_up_deg>85:return false
		if data.lock_range_m<=0 or data.double_tap_window_s<.05 or data.double_tap_window_s>1:return false
		if not validate_only:
			game_scene.gestures.double_tap_window_ms=roundi(data.double_tap_window_s*1000)
			game_scene.gestures.lock_range_m=data.lock_range_m
			game_scene.view.lock_range_m=data.lock_range_m
			game_scene.gestures.camera_look_up_deg=data.camera_look_up_deg
			game_scene.view.camera_look_up_deg=data.camera_look_up_deg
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
		modifier.free()
		if not validate_only:
			game_scene.view.movement_visual=data
			refresh_view()
	elif current==RENDER:
		if data.tile_m<1 or data.mesh_lod_bias<=0 or data.shadow_distance_m<0 or data.pool_limit<0 or data.pool_limit>1024 or data.pool_limit!=floor(data.pool_limit):return false
		if not validate_only:
			game_scene.view.render_config=data
			game_scene.view.arrow_pool.limit=int(data.pool_limit)
			game_scene.view.feedback.effect_pool.limit=int(data.pool_limit)
			refresh_view()
	elif current==GEAR:
		var art=game_scene.view.art
		if not data is Array or data.size()!=art.gear_visuals.size():return false
		for index in data.size():
			var row:Dictionary=data[index]
			var old:Dictionary=art.gear_visuals[index]
			if row.visual!=old.visual or row.get("role","")!=old.get("role",""):return false
			if row.anchor!="main_hand" and not art.GEAR_BONES.has(row.anchor):return false
			for part in row.parts:
				if not valid_vector(part.size_m) or not valid_vector(part.position_m) or not Color.html_is_valid(part.color):return false
				for axis in part.size_m:
					if axis<=0:return false
		if not validate_only:
			var previous_visuals:Array=art.gear_visuals
			art.gear_visuals=data
			if not refresh_models():
				art.gear_visuals=previous_visuals
				restore_models()
				return false
	elif current==PRESENTATION:
		if not apply_presentation(data,validate_only):return false
	else:
		if not data.debug_enabled is bool:return false
		for key in data:
			if key!="debug_enabled" and (not (data[key] is float or data[key] is int) or not is_finite(float(data[key]))):return false
			if key not in ["debug_enabled","impact_volume_db"] and float(data[key])<=0:return false
		for key in ["debug_sample_limit","trail_max_samples","particle_count","max_effects_per_update"]:
			if data[key]!=floor(data[key]):return false
		if data.debug_sample_limit<8 or data.debug_sample_limit>512:return false
		if data.trail_max_samples<2 or data.trail_max_samples>64:return false
		if not validate_only:
			game_scene.view.feedback.config.merge(data,true)
			game_scene.view.set_combat_debug(data.debug_enabled)
	return true

func apply_presentation(data:Dictionary,validate_only:bool)->bool:
	var art=game_scene.view.art
	var baseline:Dictionary=game_scene.bindings.parse(FileAccess.get_file_as_string(game_scene.data_root().path_join("config/presentation/catalog.yaml")))
	if data.schema_version!=baseline.schema_version or data.scene_assets!=baseline.scene_assets:
		status.text="场景资源映射由构建时导入，需写入后重新构建。"
		return false
	var entries:Dictionary=art.entries.duplicate(true)
	var rebuild:=false
	var changed_grips:Array[String]=[]
	for id:String in data.bindings:
		var row:Dictionary=data.bindings[id]
		var source:Dictionary=baseline.bindings[id]
		if row.asset_id!=source.asset_id or row.get("animations")!=source.get("animations"):
			status.text="素材或动作片段需要重新导入。可先写入项目，再构建资源。"
			return false
		if row.height_m<=0:return false
		var entry:Dictionary=entries[id]
		if entry.height!=row.height_m or entry.rotation!=row.rotation_rad:rebuild=true
		entry.height=row.height_m
		entry.rotation=row.rotation_rad
		if row.has("rig"):
			if row.rig.grip_offset_m!=entry.rig.grip_offset_m or row.rig.grip_quaternion!=entry.rig.grip_quaternion:
				changed_grips.append(id)
			for key in row.rig:
				if key in ["grip_offset_m","grip_quaternion"]:
					if key=="grip_offset_m" and not valid_vector(row.rig[key]):return false
					entry.rig[key]=row.rig[key]
				elif row.rig[key]!=source.rig[key]:
					status.text="骨架绑定需要重新导入模型。"
					return false
	if not validate_only:
		var original_entries:Dictionary=art.entries
		art.entries=entries
		if not rebuild:
			for id in changed_grips:art.update_grip(get_tree(),id)
			if changed_grips.is_empty():return true
			if game_scene.game.set_pose_sampler(game_scene.view.sample_combat_pose)!=0:
				art.entries=original_entries
				for id in changed_grips:art.update_grip(get_tree(),id)
				game_scene.game.set_pose_sampler(game_scene.view.sample_combat_pose)
				status.text="握柄参数超出有效挂点范围，已保留上一次有效握姿。"
				return false
			game_scene.view.weapon_sweep.clear_debug()
			return true
		art.offsets.clear()
		if not refresh_models():
			art.entries=original_entries
			art.offsets.clear()
			restore_models()
			return false
	return true

func refresh_view()->void:
	if network_client:game_scene.refresh_view()
	else:game_scene.refresh(true,0.0,true)

func refresh_models()->bool:
	refresh_view()
	if not game_scene.ready_to_play:return false
	if network_client:game_scene.player_hud.setup_preview(game_scene.view.art)
	else:game_scene.hud.setup_preview(game_scene.view.art)
	return true

func restore_models()->void:
	if not network_client:game_scene.ready_to_play=true
	refresh_models()
	status.text="新模型参数未通过武器挂点校验，已恢复原参数。"

func valid_vector(value:Variant,components:int=3)->bool:
	if not value is Array or value.size()!=components:return false
	for axis in value:
		if not (axis is int or axis is float) or not is_finite(float(axis)):return false
	return true
