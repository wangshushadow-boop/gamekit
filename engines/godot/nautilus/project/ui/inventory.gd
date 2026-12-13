extends VBoxContainer
const NautilusTheme=preload("res://ui/skin.gd")
const SLOT_NAMES=["主手","副手","头部","身体","腿部","脚部","戒指"]
const SLOT_ICONS=["slot_main_hand","slot_off_hand","slot_head","slot_chest","slot_legs","slot_feet","slot_ring"]
const ITEM_ICONS={"construction_hammer":"construction_hammer","spirit_herb":"spirit_herb","healing_pill":"healing_pill","warehouse":"warehouse","farmland":"farmland","furnace":"furnace","berry":"berry","seed":"seed","wood":"wood","stone":"stone","tool":"tool","steel_tool":"steel","bench":"bench","cabin":"cabin","sword":"gear_sword","axe":"gear_axe","bow":"gear_bow","shield":"gear_shield","helmet":"gear_helmet","chest":"gear_chest","leggings":"gear_leggings","boots":"gear_boots","ring":"gear_ring","leather_vest":"gear_vest"}
signal equip_requested(item_id:int,target_slot:int)
signal unequip_requested(slot:int,bag:int,cell:int)
signal move_requested(id:int,bag:int,cell:int)
signal rename_requested(bag:int,name_text:String)
signal rename_started
signal preview_rotated(delta_x:float)
var resources:Array[Label]=[]
var slots:Array[PanelContainer]=[]
var slot_images:Array[TextureRect]=[]
var items:=GridContainer.new()
var figure:=TextureRect.new()
var preview_dragging:=false
var scroll:=ScrollContainer.new()
var active_bag:=0
var bag_tabs:=HBoxContainer.new()
var rename_edit:=LineEdit.new()
var bag_buttons:Array[Button]=[]
var inventory:Dictionary={}
var blocked:=false
var feedback:=NautilusTheme.label("",14)

func set_transaction(busy:bool,notice:String)->void:
	blocked=busy
	feedback.text=notice if not notice.is_empty() else "点按穿戴 · 右键卸下"

func _ready()->void:
	add_theme_constant_override("separation",10)
	var totals:=strip()
	var icons:=["health","berry","friendship","coin","seed"]
	var names:=["生命","浆果","亲密度","金币","种子"]
	for i in icons.size():
		resources.append(NautilusTheme.metric(totals,icons[i],names[i],Color.WHITE))
	var dressing:=HBoxContainer.new()
	dressing.size_flags_vertical=SIZE_EXPAND_FILL
	add_child(dressing)
	slots.resize(7)
	slot_images.resize(7)
	add_slots(dressing,[2,3,0,5])
	figure.expand_mode=TextureRect.EXPAND_IGNORE_SIZE
	figure.stretch_mode=TextureRect.STRETCH_KEEP_ASPECT_CENTERED
	figure.size_flags_horizontal=SIZE_EXPAND_FILL
	# 仅人物预览响应旋转，装备槽及背包格保留原生物品拖放。
	figure.mouse_filter=MOUSE_FILTER_STOP
	figure.mouse_default_cursor_shape=Control.CURSOR_DRAG
	figure.gui_input.connect(func(event):
		if handle_preview_input(event):figure.accept_event())
	figure.visibility_changed.connect(func():
		if not figure.is_visible_in_tree():stop_preview_drag())
	var preview:=VBoxContainer.new()
	preview.size_flags_horizontal=SIZE_EXPAND_FILL
	dressing.add_child(preview)
	figure.size_flags_vertical=SIZE_EXPAND_FILL
	preview.add_child(figure)
	feedback.autowrap_mode=TextServer.AUTOWRAP_WORD_SMART
	preview.add_child(feedback)
	set_transaction(false,"")
	add_slots(dressing,[-1,6,1,4])
	add_child(HSeparator.new())
	var tab_scroll:=ScrollContainer.new()
	tab_scroll.vertical_scroll_mode=ScrollContainer.SCROLL_MODE_DISABLED
	tab_scroll.custom_minimum_size.y=42
	add_child(tab_scroll)
	bag_tabs.size_flags_horizontal=SIZE_EXPAND_FILL
	tab_scroll.add_child(bag_tabs)
	rename_edit.max_length=63
	rename_edit.placeholder_text="背包名称"
	rename_edit.text_submitted.connect(finish_rename)
	add_child(rename_edit)
	rename_edit.hide()
	scroll.custom_minimum_size.y=153
	scroll.horizontal_scroll_mode=ScrollContainer.SCROLL_MODE_DISABLED
	add_child(scroll)
	items.columns=5
	items.size_flags_horizontal=SIZE_EXPAND_FILL
	items.add_theme_constant_override("h_separation",6)
	items.add_theme_constant_override("v_separation",6)
	scroll.add_child(items)

func _notification(what:int)->void:
	if what==NOTIFICATION_APPLICATION_FOCUS_OUT:stop_preview_drag()

func stop_preview_drag()->void:
	preview_dragging=false
	figure.mouse_default_cursor_shape=Control.CURSOR_DRAG

func handle_preview_input(event:InputEvent)->bool:
	if event is InputEventMouseButton and event.button_index==MOUSE_BUTTON_LEFT:
		preview_dragging=event.pressed
		figure.mouse_default_cursor_shape=Control.CURSOR_MOVE if preview_dragging else Control.CURSOR_DRAG
		return true
	if event is InputEventMouseMotion and preview_dragging:
		# GUI 按下后会继续接收拖动；释放、切换面板或失焦时停止。
		if not (event.button_mask&MOUSE_BUTTON_MASK_LEFT):
			stop_preview_drag()
			return false
		preview_rotated.emit(event.relative.x)
		return true
	return false

func strip()->HBoxContainer:
	var panel:=PanelContainer.new()
	panel.add_theme_stylebox_override("panel",NautilusTheme.box(Color("#fff8ea"),13,7,NautilusTheme.EDGE,2))
	add_child(panel)
	var row:=HBoxContainer.new()
	panel.add_child(row)
	return row

func add_slots(parent:Control,order:Array)->void:
	var column:=VBoxContainer.new()
	column.alignment=BoxContainer.ALIGNMENT_CENTER
	parent.add_child(column)
	for slot:int in order:
		if slot<0:
			var space:=Control.new()
			space.custom_minimum_size.y=50
			column.add_child(space)
			continue
		var tile:=PanelContainer.new()
		tile.custom_minimum_size=Vector2(66,50)
		tile.add_theme_stylebox_override("panel",NautilusTheme.box(Color("#f6ebd5"),10,5))
		column.add_child(tile)
		slots[slot]=tile
		# 空槽显示低对比度轮廓，穿戴后用物品独立彩图替换。
		var image:=NautilusTheme.picture("resource",34)
		image.texture=slot_icon(slot)
		tile.add_child(image)
		tile.mouse_filter=Control.MOUSE_FILTER_STOP
		tile.gui_input.connect(slot_input.bind(slot))
		tile.set_drag_forwarding(drag_slot.bind(slot),can_drop_slot.bind(slot),drop_slot.bind(slot))
		slot_images[slot]=image

func slot_input(event:InputEvent,slot:int)->void:
	if blocked or not event is InputEventMouseButton or not event.pressed or event.button_index!=MOUSE_BUTTON_RIGHT:return
	for row in inventory.get("items",[]):
		if row.slot==slot:
			slots[slot].accept_event()
			unequip_requested.emit(slot,active_bag,-1)
			return

func equip_item(id:int)->void:
	if blocked:return
	var row:=item_by_id(id)
	if not row.is_empty() and row.slot<0 and row.target_slot>=0:
		equip_requested.emit(id,int(row.target_slot))

func item_by_id(id:int)->Dictionary:
	for row in inventory.get("items",[]):
		if row.id==id:return row
	return {}

func dragged_item(data:Variant)->Dictionary:
	if blocked or not data is Dictionary or not data.has_all(["id","slot","bag","cell"]):return {}
	var row:=item_by_id(int(data.id))
	return row if not row.is_empty() and row.slot==data.slot and row.bag_index==data.bag and row.slot_index==data.cell else {}

func drag_preview(row:Dictionary,source:Control)->Dictionary:
	var picture:=TextureRect.new()
	picture.texture=item_icon(row.definition)
	picture.expand_mode=TextureRect.EXPAND_IGNORE_SIZE
	picture.stretch_mode=TextureRect.STRETCH_KEEP_ASPECT_CENTERED
	picture.custom_minimum_size=Vector2(50,50)
	picture.size=Vector2(50,50)
	picture.mouse_filter=Control.MOUSE_FILTER_IGNORE
	source.set_drag_preview(picture)
	return {"id":row.id,"slot":row.slot,"bag":row.bag_index,"cell":row.slot_index}

func drag_slot(_position:Vector2,slot:int)->Variant:
	if blocked:return null
	for row in inventory.get("items",[]):
		if row.slot==slot:return drag_preview(row,slots[slot])
	return null

func drag_item(_position:Vector2,id:int,source:Control)->Variant:
	if blocked:return null
	var row:=item_by_id(id)
	if row.is_empty() or row.slot>=0:return null
	return drag_preview(row,source)

func can_drop_slot(_position:Vector2,data:Variant,slot:int)->bool:
	var row:=dragged_item(data)
	return not row.is_empty() and row.slot<0 and row.target_slot==slot

func drop_slot(position:Vector2,data:Variant,slot:int)->void:
	if can_drop_slot(position,data,slot):
		equip_requested.emit(int(data.id),slot)

func can_drop_bag(_position:Vector2,data:Variant,bag:int=-1,cell:int=-1)->bool:
	var row:=dragged_item(data)
	if row.is_empty():return false
	var target:=active_bag if bag<0 else bag
	return row.bag_index!=target or row.slot_index!=cell

func drop_bag(position:Vector2,data:Variant,bag:int=-1,cell:int=-1)->void:
	if not can_drop_bag(position,data,bag,cell):return
	var target:int=active_bag if bag<0 else bag
	var row:=dragged_item(data)
	if row.slot>=0:unequip_requested.emit(int(row.slot),target,cell)
	else:move_requested.emit(int(row.id),target,cell)

func select_bag(index:int)->void:
	active_bag=index
	cancel_rename()
	for i in bag_buttons.size():bag_buttons[i].set_pressed_no_signal(i==active_bag)
	scroll.scroll_vertical=0
	draw_items()

func draw_tabs()->void:
	for child in bag_tabs.get_children():
		bag_tabs.remove_child(child)
		child.queue_free()
	bag_buttons.clear()
	var group:=ButtonGroup.new()
	for i in inventory.bag_names.size():
		var button:=Button.new()
		button.mouse_default_cursor_shape=Control.CURSOR_POINTING_HAND
		button.text=inventory.bag_names[i]
		button.tooltip_text=button.text+" · 拖入物品"
		button.text_overrun_behavior=TextServer.OVERRUN_TRIM_ELLIPSIS
		button.custom_minimum_size=Vector2(76,36)
		button.size_flags_horizontal=SIZE_EXPAND_FILL
		button.toggle_mode=true
		button.button_group=group
		button.set_pressed_no_signal(i==active_bag)
		button.pressed.connect(select_bag.bind(i))
		button.set_drag_forwarding(Callable(),can_drop_bag.bind(i,-1),drop_bag.bind(i,-1))
		bag_tabs.add_child(button)
		bag_buttons.append(button)
	if not rename_requested.has_connections():return
	var edit:=Button.new()
	edit.mouse_default_cursor_shape=Control.CURSOR_POINTING_HAND
	edit.text="✎"
	edit.tooltip_text="重命名当前背包"
	edit.pressed.connect(start_rename)
	bag_tabs.add_child(edit)

func start_rename()->void:
	rename_started.emit()
	rename_edit.text=inventory.bag_names[active_bag]
	rename_edit.show()
	rename_edit.grab_focus()
	rename_edit.select_all()

func cancel_rename()->void:
	rename_edit.release_focus()
	rename_edit.hide()

func finish_rename(name_text:String)->void:
	var name_value:=name_text.strip_edges()
	cancel_rename()
	if not name_value.is_empty():rename_requested.emit(active_bag,name_value)

func draw_resources(state:Dictionary)->void:
	var values:Array=[state.attributes.health,state.berries,state.friendship,state.shop.gold,state.seeds]
	for i in resources.size(): resources[i].text=str(int(values[i]))

func draw_inventory(data:Dictionary)->void:
	if inventory==data:return
	var names_changed:bool=inventory.get("bag_names",[])!=data.bag_names
	inventory=data
	if active_bag>=inventory.bag_count:active_bag=0
	if names_changed:draw_tabs()
	for i in slots.size():
		slot_images[i].texture=slot_icon(i)
		slot_images[i].self_modulate=Color.WHITE
		slots[i].mouse_default_cursor_shape=Control.CURSOR_ARROW
		slots[i].tooltip_text=SLOT_NAMES[i]+"：空"
		slots[i].add_theme_stylebox_override("panel",NautilusTheme.box(Color("#f6ebd5"),10,8))
	for row in data.items:
		if row.slot<0:continue
		slots[row.slot].mouse_default_cursor_shape=Control.CURSOR_DRAG
		slot_images[row.slot].texture=item_icon(row.definition)
		slot_images[row.slot].self_modulate=Color.WHITE
		slots[row.slot].tooltip_text="%s · %s #%d\n右键卸到当前背包，或拖至指定格"%[SLOT_NAMES[row.slot],row.name,row.id]
		slots[row.slot].add_theme_stylebox_override("panel",NautilusTheme.box(Color("#e6edcf"),10,8,Color("#b6ca97")))
	draw_items()

func slot_icon(slot:int)->Texture2D:
	return NautilusTheme.item_texture(SLOT_ICONS[slot])

func item_icon(definition:String)->Texture2D:
	for row in inventory.get("items",[]):
		if row.definition==definition and not str(row.get("icon","")).is_empty():return NautilusTheme.item_texture(str(row.icon))
	return NautilusTheme.item_texture(ITEM_ICONS.get(definition.trim_prefix("nautilus_"),"item_unknown"))

func draw_items()->void:
	for cell in items.get_children():
		items.remove_child(cell)
		cell.queue_free()
	if inventory.is_empty():return
	var rows:Dictionary={}
	for row in inventory.items:
		if row.slot<0 and row.bag_index==active_bag:rows[row.slot_index]=row
	var empty:=NautilusTheme.box(Color("#e9ddc8"),10,0)
	# 按真实格号绘制，空格不压缩；每个格子都是独立拖放目标。
	for index in int(inventory.slots):
		if not rows.has(index):
			var cell:=Panel.new()
			cell.custom_minimum_size=Vector2(0,72)
			cell.size_flags_horizontal=SIZE_EXPAND_FILL
			cell.add_theme_stylebox_override("panel",empty)
			cell.set_drag_forwarding(Callable(),can_drop_bag.bind(active_bag,index),drop_bag.bind(active_bag,index))
			items.add_child(cell)
			continue
		var row:Dictionary=rows[index]
		var cell:=Button.new()
		cell.custom_minimum_size=Vector2(0,72)
		cell.size_flags_horizontal=SIZE_EXPAND_FILL
		cell.tooltip_text="%s ×%d · #%d"%[row.name,row.quantity,row.id]
		if row.target_slot>=0:
			cell.tooltip_text+="\n点击穿戴到"+SLOT_NAMES[row.target_slot]
			if row.target_slot in [0,1]:cell.tooltip_text+=" · 可拖到快捷栏"
			cell.pressed.connect(equip_item.bind(row.id))
		cell.icon=item_icon(row.definition)
		cell.vertical_icon_alignment=VERTICAL_ALIGNMENT_TOP
		cell.icon_alignment=HORIZONTAL_ALIGNMENT_CENTER
		cell.add_theme_constant_override("icon_max_width",36)
		for state in ["normal","hover","pressed","focus","hover_pressed","disabled"]:
			cell.add_theme_color_override("icon_"+state+"_color",Color.WHITE)
		cell.clip_text=true
		cell.add_theme_font_size_override("font_size",13)
		cell.text=str(row.name) if row.quantity==1 else "×"+str(row.quantity)
		cell.mouse_default_cursor_shape=Control.CURSOR_DRAG
		cell.set_drag_forwarding(drag_item.bind(row.id,cell),can_drop_bag.bind(active_bag,index),drop_bag.bind(active_bag,index))
		items.add_child(cell)
