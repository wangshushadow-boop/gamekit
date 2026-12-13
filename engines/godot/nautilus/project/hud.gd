extends CanvasLayer
# 原生控件只呈现快照，玩家操作通过信号交给游戏会话。
const NautilusTheme=preload("res://ui/skin.gd")
const Inventory=preload("res://ui/inventory.gd")
const InputSettings=preload("res://input/settings.gd")
const CombatFeedback=preload("res://combat_feedback.gd")
signal settings_requested
var settings=InputSettings.new()
var settings_button:Button
var settings_overlay:=ColorRect.new()
const STYLES=["","森林","海洋","沙漠","冰雪"]
const WEATHER=["晴","雨","风沙","雪","雾","风暴"]
signal action_requested(action:int)
signal travel_requested(id:int,action:int)
var bag:=Inventory.new()
var quickbar:=preload("res://ui/quickbar.gd").new()
var compact:=PanelContainer.new()
var portrait_icon:=TextureRect.new()
var attributes:Array[Label]=[]
var health_bar:ProgressBar
var stamina_bar:ProgressBar
var combat_status:=Label.new()
var feedback:=Label.new()
var feedback_timer:=Timer.new()
var panel:=PanelContainer.new()
var tabs:=TabContainer.new()
var panel_title:=Label.new()
var bag_symbol:=NautilusTheme.picture("bag",25)
var figures:Array[Node3D]=[]
var viewports:Array[SubViewport]=[]
var equipment_visuals:Array=[]
const Models=preload("res://models.gd")
var homestead:=preload("res://ui/homestead.gd").new()
var shop_info:=Label.new()
var chart:=Control.new()
var details:=Label.new()
var planet_choice:=ItemList.new()
var worlds:Array=[]

func button(parent:Control,title:String,handler:Callable)->Button:
	var b:=Button.new()
	b.text=title
	b.pressed.connect(handler)
	parent.add_child(b)
	return b

func _ready()->void:
	var root:=Control.new()
	root.theme=NautilusTheme.theme()
	root.mouse_filter=Control.MOUSE_FILTER_IGNORE
	add_child(root)
	root.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
	var personal:=VBoxContainer.new()
	root.add_child(personal)
	personal.position=Vector2(16,16)
	personal.mouse_filter=Control.MOUSE_FILTER_IGNORE
	personal.add_child(compact)
	compact.size_flags_horizontal=Control.SIZE_SHRINK_BEGIN
	var summary:=HBoxContainer.new()
	summary.add_theme_constant_override("separation",12)
	compact.add_child(summary)
	var frame:=PanelContainer.new()
	frame.add_theme_stylebox_override("panel",NautilusTheme.box(Color("#ced9ac"),10,1,Color("#ced9ac")))
	summary.add_child(frame)
	portrait_icon.custom_minimum_size=Vector2(82,82)
	portrait_icon.expand_mode=TextureRect.EXPAND_IGNORE_SIZE
	portrait_icon.stretch_mode=TextureRect.STRETCH_KEEP_ASPECT_CENTERED
	frame.add_child(portrait_icon)
	var grid:=GridContainer.new()
	grid.columns=2
	grid.add_theme_constant_override("h_separation",13)
	grid.add_theme_constant_override("v_separation",4)
	summary.add_child(grid)
	var symbols:=["star","health","attack","defense","speed","stamina"]
	var names:=["等级","生命","攻击","防御","移速","体力"]
	for i in symbols.size():
		var tint:=Color.WHITE if i in [1,5] else NautilusTheme.GREEN
		attributes.append(NautilusTheme.metric(grid,symbols[i],names[i],tint))
	health_bar=add_meter(attributes[1],Color("#bb4350"))
	stamina_bar=add_meter(attributes[5],Color("#187d68"))
	root.add_child(panel)
	panel.mouse_force_pass_scroll_events=false
	panel.set_anchors_and_offsets_preset(Control.PRESET_RIGHT_WIDE)
	panel.offset_left=-464
	panel.offset_right=-16
	panel.offset_top=16
	panel.offset_bottom=-16
	panel.add_theme_stylebox_override("panel",NautilusTheme.box(NautilusTheme.CREAM,18,2,Color("#fffaec"),6))
	var drawer:=VBoxContainer.new()
	panel.add_child(drawer)
	var header:=PanelContainer.new()
	var header_style:=NautilusTheme.box(Color("#305e3d"),16,10,Color("#305e3d"))
	header_style.corner_radius_bottom_left=0
	header_style.corner_radius_bottom_right=0
	header.add_theme_stylebox_override("panel",header_style)
	drawer.add_child(header)
	var bar:=HBoxContainer.new()
	header.add_child(bar)
	bar.add_child(bag_symbol)
	panel_title.add_theme_color_override("font_color",NautilusTheme.CREAM)
	panel_title.size_flags_horizontal=Control.SIZE_EXPAND_FILL
	bar.add_child(panel_title)
	var close:=button(bar,"×",panel.hide)
	close.tooltip_text="关闭（Esc）"
	close.custom_minimum_size=Vector2(34,34)
	close.add_theme_stylebox_override("normal",NautilusTheme.box(NautilusTheme.CREAM,17,2,NautilusTheme.CREAM))
	drawer.add_child(tabs)
	tabs.size_flags_vertical=Control.SIZE_EXPAND_FILL
	tabs.tabs_visible=false
	bag.name="背包"
	tabs.add_child(bag)
	bag.preview_rotated.connect(rotate_preview)
	for name_text in ["家园","商店","星图"]:
		var tab:=VBoxContainer.new()
		tab.name=name_text
		tabs.add_child(tab)
	tabs.get_child(1).add_child(homestead)
	homestead.size_flags_vertical=Control.SIZE_EXPAND_FILL
	homestead.gather.connect(action_requested.emit)
	tabs.get_child(2).add_child(shop_info)
	for entry in [[2,5,"买浆果"],[2,6,"卖浆果"],[2,7,"买种子"],[2,8,"买工具"]]:
		button(tabs.get_child(entry[0]),entry[2],action_requested.emit.bind(entry[1]))
	var map:=tabs.get_child(3)
	chart.custom_minimum_size=Vector2(300,100)
	map.add_child(chart)
	chart.draw.connect(draw_chart)
	chart.gui_input.connect(chart_input)
	planet_choice.custom_minimum_size=Vector2(300,105)
	map.add_child(planet_choice)
	map.add_child(details)
	planet_choice.item_selected.connect(select_planet)
	var travel_row:=HBoxContainer.new()
	map.add_child(travel_row)
	for entry in [[0,"访问"],[1,"认领 / 迁居"],[2,"放弃家园"]]:
		button(travel_row,entry[1],request_travel.bind(entry[0]))
	button(travel_row,"关闭",panel.hide)
	panel.hide()
	# 状态与回执跟随属性栏，给左下角的联机操作和事务结果留出位置。
	for label in [combat_status,feedback]:
		personal.add_child(label)
		label.size_flags_horizontal=Control.SIZE_SHRINK_BEGIN
		label.mouse_filter=Control.MOUSE_FILTER_IGNORE
		label.hide()
	combat_status.add_theme_stylebox_override("normal",NautilusTheme.box(NautilusTheme.GREEN,10,6))
	combat_status.add_theme_color_override("font_color",NautilusTheme.CREAM)
	feedback.add_theme_stylebox_override("normal",NautilusTheme.box(NautilusTheme.CREAM,10,6))
	add_child(feedback_timer)
	feedback_timer.one_shot=true
	feedback_timer.timeout.connect(feedback.hide)
	settings_button=button(root,"设置",settings_requested.emit)
	settings_button.set_anchors_and_offsets_preset(Control.PRESET_BOTTOM_RIGHT)
	settings_button.offset_left=-96
	settings_button.offset_top=-56
	settings_button.offset_right=-16
	settings_button.offset_bottom=-16
	root.add_child(quickbar)
	quickbar.set_anchors_and_offsets_preset(Control.PRESET_BOTTOM_WIDE)
	quickbar.alignment=BoxContainer.ALIGNMENT_CENTER
	quickbar.offset_top=-64
	quickbar.offset_bottom=-12
	quickbar.hide()
	# 给拖放目标留出一行，背包窄窗口下也不会挡住快捷槽。
	panel.visibility_changed.connect(func():panel.offset_bottom=-82 if panel.visible and tabs.current_tab==0 else -16)
	tabs.tab_changed.connect(func(index):panel.offset_bottom=-82 if index==0 else -16)
	root.add_child(settings_overlay)
	settings_overlay.color=Color(0,0,0,.45)
	settings_overlay.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
	settings_overlay.mouse_filter=Control.MOUSE_FILTER_STOP
	settings_overlay.add_child(settings)
	settings_overlay.hide()
	settings.set_anchors_and_offsets_preset(Control.PRESET_CENTER)
	settings.offset_left=-290
	settings.offset_right=290
	settings.offset_top=-290
	settings.offset_bottom=290

func notice(message:String)->void:
	if feedback.visible and feedback.text==message:return
	feedback.text=message
	feedback.show()
	feedback_timer.start(2.)

func setup_preview(art)->void:
	for viewport in viewports:viewport.queue_free()
	viewports.clear()
	figures.clear()
	# 头像和装备各取独立正交构图，只在装备变化或预览旋转时重绘。
	for face:bool in [true,false]:
		var port:=SubViewport.new()
		port.own_world_3d=true
		port.transparent_bg=true
		port.size=Vector2i(192,192) if face else Vector2i(320,360)
		add_child(port)
		viewports.append(port)
		var actor:Node3D=art.instantiate("player")
		figures.append(actor)
		Models.set_equipment(actor,equipment_visuals)
		port.add_child(actor)
		# 预览采样待机动画，避免显示导入模型默认的 T pose。
		art.animate(actor,["idle_loop"],true)
		if actor.has_meta("clips"):
			var animation:AnimationPlayer=actor.get_meta("clips")
			animation.advance(.18)
		var environment:=Environment.new()
		environment.ambient_light_source=Environment.AMBIENT_SOURCE_COLOR
		environment.ambient_light_color=Color("#fff4df")
		environment.ambient_light_energy=1.0
		var camera:=Camera3D.new()
		camera.environment=environment
		camera.projection=Camera3D.PROJECTION_ORTHOGONAL
		camera.size=1.02 if face else 1.92
		var center_y:=1.28 if face else .83
		port.add_child(camera)
		camera.position=Vector3(0,center_y,-4)
		camera.look_at(Vector3(0,center_y,0))
		var light:=DirectionalLight3D.new()
		port.add_child(light)
		light.position=Vector3(-3,4,-5)
		light.look_at(Vector3.ZERO)
		port.render_target_update_mode=SubViewport.UPDATE_ONCE
		if face:portrait_icon.texture=port.get_texture()
		else:bag.figure.texture=port.get_texture()

func rotate_preview(delta_x:float)->void:
	# 仅旋转背包的独立模型（索引 1），头像和世界角色不参与。
	if figures.size()<2:return
	var actor:=figures[1]
	actor.rotation.y=fposmod(actor.rotation.y+delta_x*.012,TAU)
	viewports[1].render_target_update_mode=SubViewport.UPDATE_ONCE

func show_tab(index:int)->void:
	if panel.visible and tabs.current_tab==index:
		panel.hide()
	else:
		tabs.current_tab=index
		bag_symbol.visible=index==0
		panel_title.text=["","家园工作台","家园商店","宇宙星图"][index]
		panel.show()

func add_meter(value_label:Label, color:Color)->ProgressBar:
	value_label.custom_minimum_size=Vector2(112,23)
	value_label.horizontal_alignment=HORIZONTAL_ALIGNMENT_CENTER
	value_label.vertical_alignment=VERTICAL_ALIGNMENT_CENTER
	value_label.add_theme_font_size_override("font_size",15)
	value_label.add_theme_color_override("font_color",Color.WHITE)
	value_label.add_theme_color_override("font_outline_color",Color("#172829"))
	value_label.add_theme_constant_override("outline_size",3)
	var bar:=ProgressBar.new()
	bar.show_percentage=false
	bar.step=0
	bar.mouse_filter=Control.MOUSE_FILTER_IGNORE
	bar.show_behind_parent=true
	for style in ["background","fill"]:
		var box:=StyleBoxFlat.new()
		box.bg_color=color if style=="fill" else Color("#344746")
		box.set_corner_radius_all(6)
		bar.add_theme_stylebox_override(style,box)
	value_label.add_child(bar)
	bar.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
	return bar

func draw_personal_state(state:Dictionary)->void:
	combat_status.text=CombatFeedback.action_text(state)
	combat_status.visible=not combat_status.text.is_empty()
	var a:Dictionary=state.attributes
	health_bar.max_value=maxf(a.max_health,0.001)
	health_bar.value=a.health
	stamina_bar.max_value=maxf(a.max_stamina,0.001)
	stamina_bar.value=a.stamina
	var values:Array=["—","%d / %d"%[ceili(a.health),ceili(a.max_health)],str(a.attack).trim_suffix(".0"),str(a.defense).trim_suffix(".0"),"%.1f"%a.speed,"%d / %d"%[ceili(a.stamina),ceili(a.max_stamina)]]
	for i in attributes.size(): attributes[i].text=values[i]
	bag.draw_resources(state)
	if equipment_visuals!=state.equipment_visuals:
		equipment_visuals=state.equipment_visuals.duplicate()
		for i in figures.size():
			Models.set_equipment(figures[i],equipment_visuals)
			viewports[i].render_target_update_mode=SubViewport.UPDATE_ONCE

func draw_state(state:Dictionary)->void:
	draw_personal_state(state)
	shop_info.text="浆果 买 %d / 卖 %d　种子 %d　工具 %d\n%s" % [state.shop.buy,state.shop.sell,state.shop.seed,state.shop.tool,"可交易" if state.shop.near else "请靠近家园商店"]

func set_planets(rows:Array)->void:
	worlds=rows
	planet_choice.clear()
	for row in rows:
		planet_choice.add_item("%s　%s" % [row.id,STYLES[row.style]])
	if not rows.is_empty(): select_planet(0)
	chart.queue_redraw()

func select_planet(index:int)->void:
	planet_choice.select(index)
	planet_choice.ensure_current_is_visible()
	var row:Dictionary=worlds[index]
	details.text="%s · %s · %.0f℃ · %s" % [STYLES[row.style],WEATHER[row.weather],row.temperature,["无主","私人","已放弃","公共"][row.status]]
	chart.queue_redraw()

func point(row:Dictionary)->Vector2:
	var extent:=1.0
	for p in worlds: extent=maxf(extent,maxf(absf(p.position.x),absf(p.position.z)))
	return chart.size*.5+Vector2(row.position.x,row.position.z)/extent*(chart.size*.45)

func draw_chart()->void:
	for i in worlds.size():
		chart.draw_circle(point(worlds[i]),5 if planet_choice.is_selected(i) else 3,Color.GOLD if planet_choice.is_selected(i) else Color.LIGHT_BLUE)

func chart_input(event:InputEvent)->void:
	if event is InputEventMouseButton and event.pressed and event.button_index==MOUSE_BUTTON_LEFT:
		for i in worlds.size():
			if point(worlds[i]).distance_to(event.position)<10:
				select_planet(i)
				break

func request_travel(action:int)->void:
	var selected:=planet_choice.get_selected_items()
	if selected.size(): travel_requested.emit(worlds[selected[0]].id,action)
