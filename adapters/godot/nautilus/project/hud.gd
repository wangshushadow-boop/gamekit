extends CanvasLayer
# UI 只提交动作或旅行请求；数量、技能属性与所有权均取自游戏会话。
signal action_requested(action: int)
signal travel_requested(id: int, action: int)
signal home_requested(seed: int,style: int)
var stats:=Label.new()
var feedback:=Label.new()
var panel:=PanelContainer.new()
var tabs:=TabContainer.new()
var items:=ItemList.new()
var bag_text:=Label.new()
var planet_choice:=ItemList.new()
var chart:=Control.new()
var details:=Label.new()
var intro:=PanelContainer.new()
var worlds:Array=[]
var intro_title:=Label.new()
var preview:Node3D
var preview_port:=SubViewport.new()
var portrait_icon:=TextureRect.new()
var filters:=OptionButton.new()
var current_inventory:Dictionary={}
var equipment:=Label.new()
var home_info:=Label.new()
var shop_info:=Label.new()
const STYLES=["","森林","海洋","沙漠","冰雪"]
const WEATHER=["晴","雨","风沙","雪","雾","风暴"]

func button(parent:Control,title:String,handler:Callable)->Button:
	var b:=Button.new()
	b.text=title
	b.pressed.connect(handler)
	parent.add_child(b)
	return b

func _ready()->void:
	var compact:=PanelContainer.new()
	compact.position=Vector2(14,14)
	add_child(compact)
	var summary:=HBoxContainer.new()
	compact.add_child(summary)
	portrait_icon.custom_minimum_size=Vector2(56,64)
	portrait_icon.expand_mode=TextureRect.EXPAND_IGNORE_SIZE
	portrait_icon.stretch_mode=TextureRect.STRETCH_KEEP_ASPECT_CENTERED
	summary.add_child(portrait_icon)
	summary.add_child(stats)
	feedback.position=Vector2(14,80)
	add_child(feedback)
	panel.position=Vector2(14,118)
	panel.custom_minimum_size=Vector2(510,385)
	add_child(panel)
	panel.add_child(tabs)
	for name_text in ["背包","家园","商店","星图"]:
		var tab:=VBoxContainer.new()
		tab.name=name_text
		tabs.add_child(tab)
	var bag:=tabs.get_child(0)
	bag.add_child(bag_text)
	for title in ["全部","防具","材料及种子","食物","武器及工具","其他"]:
		filters.add_item(title)
	bag.add_child(filters)
	filters.item_selected.connect(func(_index):populate_items())
	var columns:=HBoxContainer.new()
	bag.add_child(columns)
	var portrait:=SubViewportContainer.new()
	portrait.custom_minimum_size=Vector2(130,205)
	columns.add_child(portrait)
	preview_port.size=Vector2i(130,205)
	preview_port.own_world_3d=true
	portrait.add_child(preview_port)
	items.custom_minimum_size=Vector2(300,205)
	items.max_columns=5
	items.fixed_column_width=66
	items.same_column_width=true
	items.item_activated.connect(func(index):
		if items.get_item_metadata(index)=="nautilus_steel_tool":action_requested.emit(9))
	columns.add_child(items)
	bag.add_child(equipment)
	button(bag,"装备工具",func():action_requested.emit(9))
	tabs.get_child(1).add_child(home_info)
	tabs.get_child(2).add_child(shop_info)
	for entry in [[1,10,"采木"],[1,11,"采石"],[1,12,"制作长椅"],[1,13,"制作小屋"],[1,14,"摆放长椅"],[1,15,"摆放小屋"],[1,16,"收回建筑"],[2,5,"买浆果"],[2,6,"卖浆果"],[2,7,"买种子"],[2,8,"买工具"]]:
		button(tabs.get_child(entry[0]),entry[2],action_requested.emit.bind(entry[1]))
	var map:=tabs.get_child(3)
	chart.custom_minimum_size=Vector2(470,100)
	map.add_child(chart)
	chart.draw.connect(draw_chart)
	chart.gui_input.connect(chart_input)
	planet_choice.custom_minimum_size=Vector2(420,105)
	map.add_child(planet_choice)
	map.add_child(details)
	planet_choice.item_selected.connect(select_planet)
	var travel_row:=HBoxContainer.new()
	map.add_child(travel_row)
	for entry in [[0,"访问"],[1,"认领 / 迁居"],[2,"放弃家园"]]:
		button(travel_row,entry[1],request_travel.bind(entry[0]))
	button(travel_row,"关闭",panel.hide)
	panel.hide()
	intro.set_anchors_and_offsets_preset(Control.PRESET_CENTER)
	add_child(intro)
	var form:=VBoxContainer.new()
	intro.add_child(form)
	intro_title.text="Nautilus · 选择你的家园"
	form.add_child(intro_title)
	var style:=OptionButton.new()
	for i in range(1,5): style.add_item(STYLES[i],i)
	form.add_child(style)
	var seed_box:=SpinBox.new()
	seed_box.prefix="Seed "
	seed_box.max_value=4294967295
	seed_box.value=randi()
	form.add_child(seed_box)
	button(form,"进入星球",func():home_requested.emit(int(seed_box.value),style.get_selected_id()))
	intro.hide()

func setup_preview(art)->void:
	preview=art.instantiate("player")
	preview_port.add_child(preview)
	var camera:=Camera3D.new()
	preview_port.add_child(camera)
	camera.position=Vector3(0,1,-2.5)
	camera.look_at(Vector3(0,.8,0))
	var light:=DirectionalLight3D.new()
	preview_port.add_child(light)
	light.rotation_degrees=Vector3(-35,160,0)
	preview_port.render_target_update_mode=SubViewport.UPDATE_ALWAYS
	portrait_icon.texture=preview_port.get_texture()

func show_tab(index:int)->void:
	if panel.visible and tabs.current_tab==index:
		panel.hide()
	else:
		tabs.current_tab=index
		panel.show()

func draw_state(state:Dictionary)->void:
	var a:Dictionary=state.attributes
	stats.text="等级 —　　 生命 %.0f/%.0f\n攻击 %.1f　 防御 %.1f\n移速 %.1f　 体力 %.0f/%.0f" % [a.health,a.max_health,a.attack,a.defense,a.speed,a.stamina,a.max_stamina]
	bag_text.text="生命 %.0f　浆果 %d　亲密 %d　金币 %d　种子 %d" % [a.health,state.berries,state.friendship,state.shop.gold,state.seeds]
	home_info.text="木材 %s　石料 %s　长椅 %s　小屋 %s" % [state.wood,state.stone,state.benches,state.cabins]
	shop_info.text="浆果 买 %d / 卖 %d　种子 %d　工具 %d\n%s" % [state.shop.buy,state.shop.sell,state.shop.seed,state.shop.tool,"可交易" if state.shop.near else "请靠近家园商店"]
	if preview and preview.has_meta("axe_head"): preview.get_meta("axe_head").albedo_color=Color.LIGHT_STEEL_BLUE if state.equipped else Color.SLATE_GRAY

func draw_inventory(data:Dictionary)->void:
	if data==current_inventory:return
	current_inventory=data
	populate_items()

func populate_items()->void:
	items.clear()
	if current_inventory.is_empty():return
	var worn:=PackedStringArray(["主手 —","副手 —","头部 —","身体 —","腿部 —","脚部 —","戒指 —"])
	for row in current_inventory.items:
		if row.slot>=0:
			worn[row.slot]=worn[row.slot].replace("—",row.name)
			continue
		var category:int={"armor":1,"resource":2,"seed":2,"food":3,"weapon":4}.get(row.category,5)
		if filters.selected==0 or filters.selected==category:
			var index:=items.add_item("%s ×%d" % [row.name,row.quantity])
			items.set_item_metadata(index,row.definition)
	var slots:int=current_inventory.slots+current_inventory.tool_slots if filters.selected==0 else maxi(10,ceili(items.item_count/5.0)*5)
	while items.item_count<slots:
		items.add_item("·",null,false)
	equipment.text="已装备："+"　".join(worn.slice(0,3))+"\n"+"　".join(worn.slice(3))+"　　背包 %d/%d"%[current_inventory.used,current_inventory.slots]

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
