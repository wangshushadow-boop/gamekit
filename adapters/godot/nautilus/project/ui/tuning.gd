extends ColorRect
# 按行保留项目 YAML 的原始注释、顺序和数值以外的内容。
signal closed
var game_scene
const FILES={
	"world":"games/nautilus/world.yaml",
	"actions":"games/nautilus/templates/combat/actions.yaml",
	"feedback":"adapters/godot/nautilus/project/combat_feedback.yaml",
	"movement":"adapters/godot/nautilus/project/movement_visual.yaml",
	"input":"adapters/godot/nautilus/project/input_behavior.yaml"
}
const GROUPS={
	"选敌与接敌":"melee_assist_range_m attack_assist_angle_deg attack_approach_max_s sweep_approach_m sword_range_m axe_range_m bow_range_m lock_range_m",
	"蓄力与攻击":"attack_hold_threshold_s attack_charge_max_s attack_prepare_min_s attack_charge_damage_max attack_dodge_cancel_phase weapon_switch_s",
	"移动与跳跃":"sprint_speed crouch_speed turn_speed jump_speed jump_min_speed jump_hold_max_s gravity player_radius_m double_tap_window_s",
	"闪避与体力":"dodge_duration_s dodge_distance_m dodge_stamina dodge_invulnerable_s step_dodge_duration_s step_dodge_distance_m step_dodge_stamina step_dodge_invulnerable_s sprint_stamina_per_s stamina_regen_mps stamina_regen_delay_s",
	"格挡与反击":"guard_damage_factor guard_half_angle_deg guard_stamina guard_stun_s counter_window_s counter_damage_scale perfect_guard_s perfect_guard_stamina perfect_guard_stun_s perfect_counter_window_s",
	"韧性与击退":"rabbit_poise beast_poise charge_poise_scale poise_recovery_per_s hit_stun_s hit_stun_cooldown_s knockback_m knockback_s",
	"怪物行为":"rest windup charge_speed charge_height beast_alert_range_m beast_charge_start_m beast_leash_m beast_chase_speed_mps",
	"采集、制作与交易":"reach regrow resource_regrow_s shop_reach bench_wood cabin_wood cabin_stone"
}
const ACTION_KEYS="windup_s active_s recovery_s stamina_cost damage_scale impact_scale buffer_s cancel_recovery_s"
var rows:Array[Dictionary]=[]
var documents:Dictionary={}
var baseline:Dictionary={}
var modified:Dictionary={}
var session_changes:Dictionary={}
var category:=OptionButton.new()
var fields:=VBoxContainer.new()
var status:=Label.new()
var save_button:=Button.new()
var project_root:=""
var scroll:=ScrollContainer.new()

func _ready()->void:
	hide()
	set_anchors_and_offsets_preset(PRESET_FULL_RECT)
	color=Color(0.04,0.06,0.08,0.75)
	var shell:=PanelContainer.new()
	add_child(shell)
	shell.set_anchors_and_offsets_preset(PRESET_FULL_RECT)
	shell.anchor_left=.12
	shell.anchor_right=.88
	shell.anchor_top=.08
	shell.anchor_bottom=.92
	var layout:=VBoxContainer.new()
	shell.add_child(layout)
	var bar:=HBoxContainer.new()
	layout.add_child(bar)
	var title:=Label.new()
	title.text="游戏参数"
	title.size_flags_horizontal=SIZE_EXPAND_FILL
	bar.add_child(title)
	save_button.text="写入项目文件"
	save_button.pressed.connect(save_files)
	bar.add_child(save_button)
	var close:=Button.new()
	close.text="关闭（F8）"
	close.pressed.connect(dismiss)
	bar.add_child(close)
	layout.add_child(category)
	category.item_selected.connect(show_group)
	layout.add_child(scroll)
	scroll.size_flags_vertical=SIZE_EXPAND_FILL
	scroll.add_child(fields)
	fields.size_flags_horizontal=SIZE_EXPAND_FILL
	layout.add_child(status)
	status.autowrap_mode=TextServer.AUTOWRAP_WORD_SMART

func dismiss()->void:
	hide()
	closed.emit()

func open_panel()->void:
	if documents.is_empty():
		project_root=OS.get_environment("GAMEKIT_PROJECT_ROOT")
		if project_root.is_empty():
			var dir:String=game_scene.data_root()
			while dir!=dir.get_base_dir():
				if FileAccess.file_exists(dir.path_join(FILES.world)):
					project_root=dir
					break
				dir=dir.get_base_dir()
		for name in GROUPS:category.add_item(name)
		for doc in FILES:
			var path:String=game_scene.data_root().path_join("world.yaml" if doc=="world" else "templates/combat/actions.yaml")
			if doc=="feedback":path="res://combat_feedback.yaml"
			if doc=="movement":path="res://movement_visual.yaml"
			if doc=="input":path="res://input_behavior.yaml"
			var content:=FileAccess.get_file_as_string(path).replace("\r\n","\n")
			documents[doc]=content
			baseline[doc]=content
			index_rows(doc,content)
		category.select(0)
		show_group(0)
	status.text="修改后回车或移开焦点即可应用；写入项目文件后，下次构建也会使用这些值。"
	if project_root.is_empty():status.text="当前运行目录未关联源码；修改仅在本次游戏中生效。"
	update_save()
	show()
	move_to_front()

func index_rows(doc:String,content:String)->void:
	var lines:=content.split("\n")
	var note:=""
	var action:=""
	for i in lines.size():
		var line:=lines[i].strip_edges()
		if line.begins_with("#"):
			note=line.substr(1).strip_edges()
			continue
		var key:=line.get_slice(":",0).strip_edges().trim_prefix("\"").trim_suffix("\"")
		var scalar:=line.get_slice("#",0).get_slice(":",1).strip_edges().trim_suffix(",")
		if key=="- id":action=scalar.trim_prefix("\"").trim_suffix("\"")
		if not scalar.is_valid_float():continue
		var group:=""
		if doc=="actions":
			if key not in ACTION_KEYS.split(" "):continue
			group="招式 · "+action
		elif doc=="movement":
			if key=="jump_prepare_sample_phase":continue # 该采样由骨骼初始化时生成。
			group="运动表现"
		elif doc=="feedback" and game_scene.view.feedback.config.clip_contact_phases.has(key):
			group="动画接触帧"
		elif doc=="feedback":
			if not line.begins_with("\"") or not game_scene.view.feedback.config.has(key):continue
			group="战斗表现与诊断"
		else:
			for name in GROUPS:
				if key in GROUPS[name].split(" "):
					group=name
					break
		if group.is_empty():continue
		if not has_group(group):category.add_item(group)
		var help:=line.substr(line.find("#")+1).strip_edges() if "#" in line else note
		rows.append({"doc":doc,"key":key,"group":group,"line":i,"value":scalar,"help":help})

func has_group(group:String)->bool:
	for i in category.item_count:
		if category.get_item_text(i)==group:return true
	return false

func show_group(index:int)->void:
	for child in fields.get_children():
		fields.remove_child(child)
		child.queue_free()
	scroll.scroll_vertical=0
	for row in rows:
		if row.group!=category.get_item_text(index):continue
		var line:=HBoxContainer.new()
		fields.add_child(line)
		var label:=Label.new()
		label.text=str(row.help).split("，")[0].split("；")[0]
		if row.group=="动画接触帧":label.text=row.key
		label.text_overrun_behavior=TextServer.OVERRUN_TRIM_ELLIPSIS
		label.size_flags_horizontal=SIZE_EXPAND_FILL
		label.mouse_filter=MOUSE_FILTER_STOP
		label.tooltip_text="%s\n%s"%[row.help,row.key]
		line.add_child(label)
		var edit:=LineEdit.new()
		edit.custom_minimum_size.x=105
		edit.text=row.value
		line.add_child(edit)
		edit.text_submitted.connect(func(_text):edit.release_focus())
		edit.focus_exited.connect(apply_edit.bind(row,edit))

func apply_edit(row:Dictionary,edit:LineEdit)->void:
	var raw:=edit.text.strip_edges()
	if raw==row.value:return
	edit.text=row.value
	if not raw.is_valid_float() or not is_finite(raw.to_float()):
		status.text="请输入有效数字："+str(row.key)
		return
	var doc:String=row.doc
	var lines:PackedStringArray=documents[doc].split("\n")
	var line:String=lines[row.line]
	var colon:=line.find(":")+1
	var start:=line.find(str(row.value),colon)
	if start<colon:return
	lines[row.line]=line.left(start)+raw+line.substr(start+str(row.value).length())
	var next:="\n".join(lines)
	var ok:=false
	if doc=="world" or doc=="actions":
		ok=game_scene.game.apply_tuning(doc=="actions",next)==0
	else:
		# JSON 兼容 YAML 的数值必须使用 JSON 可重新解析的拼写。
		var parsed:Variant=JSON.parse_string(raw)
		ok=(parsed is float or parsed is int) and apply_visual(row.key,raw.to_float())
	if not ok:
		status.text="未应用 %s，请检查取值、关联参数或当前攻击状态。"%row.key
		return
	documents[doc]=next
	row.value=raw
	edit.text=raw
	if next==baseline[doc]:modified.erase(doc)
	else:modified[doc]=true
	session_changes[doc]=true
	status.text="已应用："+str(row.key)
	update_save()

func apply_visual(key:String,value:float)->bool:
	var visual:Dictionary=game_scene.view.movement_visual
	if visual.has(key):
		if value<0 or (key!="jump_prepare_blend_speed" and value>1):return false
		if key=="jump_prepare_blend_speed" and value<=0:return false
		if key=="roll_turn_in_phase" and (value<=0 or value>=float(visual.roll_turn_out_phase)):return false
		if key=="roll_turn_out_phase" and (value>=1 or value<=float(visual.roll_turn_in_phase)):return false
		visual[key]=value
		return true
	var phases:Dictionary=game_scene.view.feedback.config.clip_contact_phases
	if phases.has(key):
		if value<=0 or value>=1:return false
		phases[key]=value
		return true
	match key:
		"double_tap_window_s":
			if value<.05 or value>1:return false
			game_scene.gestures.double_tap_window_ms=roundi(value*1000)
		"lock_range_m":
			if value<=0:return false
			game_scene.view.lock_range_m=value
		_:
			if key!="impact_volume_db" and value<=0:return false
			if key in ["sweep_substeps","debug_sample_limit","trail_max_samples","particle_count","max_effects_per_update"] and floor(value)!=value:return false
			if key=="debug_sample_limit" and (value<8 or value>512):return false
			if key=="sweep_substeps" and value>8:return false
			if key=="trail_max_samples" and (value<2 or value>64):return false
			if key=="shield_guard_phase" and value>1:return false
			game_scene.view.feedback.config[key]=value
			if key=="debug_sample_limit":game_scene.view.set_combat_debug(game_scene.view.combat_debug.enabled)
	return true

func reapply()->void:
	for doc in session_changes:
		if doc in ["world","actions"] and game_scene.game.apply_tuning(doc=="actions",documents[doc])!=0:
			push_error("无法恢复本次调参："+str(doc))

func update_save()->void:
	save_button.disabled=modified.is_empty() or project_root.is_empty()

func save_files()->void:
	for doc in modified.keys():
		var path:=project_root.path_join(FILES[doc]).simplify_path()
		var old:=FileAccess.get_file_as_string(path)
		if not FileAccess.file_exists(path) or old.replace("\r\n","\n")!=baseline[doc]:
			status.text="项目文件与加载版本不一致，请先核对："+path
			return
		var temp:=path+".tmp-"+str(OS.get_process_id())
		var file:=FileAccess.open(temp,FileAccess.WRITE)
		if not file:
			status.text="无法写入："+path
			return
		var content:String=documents[doc]
		var ok:=file.store_string(content.replace("\n","\r\n") if "\r\n" in old else content)
		file.flush()
		ok=ok and file.get_error()==OK
		file.close()
		if not ok or DirAccess.rename_absolute(temp,path)!=OK:
			DirAccess.remove_absolute(temp)
			status.text="写入失败："+path
			return
		baseline[doc]=content
		modified.erase(doc)
	status.text="已写入项目配置文件。"
	update_save()
