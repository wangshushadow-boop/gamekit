extends VBoxContainer
const NautilusTheme=preload("res://ui/skin.gd")
const SLOT_NAMES=["主手","副手","头部","身体","腿部","脚部","戒指"]
const SLOT_ICONS=["slot_main_hand","slot_off_hand","slot_head","slot_chest","slot_legs","slot_feet","slot_ring"]
const FILTERS=["全部","防具","材料及种子","食物","武器及工具","其他"]
const ITEM_ICONS={"berry":"berry","seed":"seed","wood":"wood","stone":"stone","tool":"tool","steel_tool":"steel","bench":"bench","cabin":"cabin","sword":"gear_sword","axe":"gear_axe","bow":"gear_bow","shield":"gear_shield","helmet":"gear_helmet","chest":"gear_chest","leggings":"gear_leggings","boots":"gear_boots","ring":"gear_ring","leather_vest":"gear_vest"}
signal equip_requested(item_id:int,target_slot:int)
signal unequip_requested(slot:int)
var resources:Array[Label]=[]
var slots:Array[PanelContainer]=[]
var slot_images:Array[TextureRect]=[]
var items:=GridContainer.new()
var figure:=TextureRect.new()
var scroll:=ScrollContainer.new()
var active_filter:=0
var inventory:Dictionary={}

func _ready()->void:
	add_theme_constant_override("separation",10)
	var totals:=strip()
	var icons:=["health","berry","friendship","coin","seed"]
	var names:=["生命","浆果","亲密度","金币","种子"]
	for i in icons.size():
		resources.append(NautilusTheme.metric(totals,icons[i],names[i],Color.WHITE))
	var filters:=strip()
	var group:=ButtonGroup.new()
	for i in FILTERS.size():
		var filter:=Button.new()
		filter.toggle_mode=true
		filter.button_group=group
		filter.button_pressed=i==0
		filter.icon=NautilusTheme.icon(["grid","chest","resource","food","tool_filter","more"][i])
		filter.icon_alignment=HORIZONTAL_ALIGNMENT_CENTER
		filter.add_theme_constant_override("icon_max_width",25)
		for state in ["icon_normal_color","icon_hover_color","icon_pressed_color","icon_focus_color"]:
			filter.add_theme_color_override(state,NautilusTheme.GREEN)
		filter.add_theme_stylebox_override("normal",StyleBoxEmpty.new())
		filter.tooltip_text=FILTERS[i]
		filter.custom_minimum_size.y=39
		filter.size_flags_horizontal=SIZE_EXPAND_FILL
		filters.add_child(filter)
		filter.pressed.connect(select_filter.bind(i))
	var dressing:=HBoxContainer.new()
	dressing.size_flags_vertical=SIZE_EXPAND_FILL
	add_child(dressing)
	slots.resize(7)
	slot_images.resize(7)
	add_slots(dressing,[2,3,0,5])
	figure.expand_mode=TextureRect.EXPAND_IGNORE_SIZE
	figure.stretch_mode=TextureRect.STRETCH_KEEP_ASPECT_CENTERED
	figure.size_flags_horizontal=SIZE_EXPAND_FILL
	figure.mouse_filter=MOUSE_FILTER_IGNORE
	dressing.add_child(figure)
	add_slots(dressing,[-1,6,1,4])
	add_child(HSeparator.new())
	scroll.custom_minimum_size.y=153
	scroll.horizontal_scroll_mode=ScrollContainer.SCROLL_MODE_DISABLED
	add_child(scroll)
	items.columns=5
	items.size_flags_horizontal=SIZE_EXPAND_FILL
	items.add_theme_constant_override("h_separation",6)
	items.add_theme_constant_override("v_separation",6)
	scroll.add_child(items)
	# 背包区域和各个格子都接受来自装备槽的卸下拖放。
	scroll.set_drag_forwarding(Callable(),can_drop_bag,drop_bag)
	items.set_drag_forwarding(Callable(),can_drop_bag,drop_bag)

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
		tile.set_drag_forwarding(drag_slot.bind(slot),can_drop_slot.bind(slot),drop_slot.bind(slot))
		slot_images[slot]=image

func item_by_id(id:int)->Dictionary:
	for row in inventory.get("items",[]):
		if row.id==id:return row
	return {}

func dragged_item(data:Variant)->Dictionary:
	if not data is Dictionary or not data.has("id") or not data.has("slot"):return {}
	var row:=item_by_id(int(data.id))
	return row if not row.is_empty() and row.slot==data.slot else {}

func drag_preview(row:Dictionary,source:Control)->Dictionary:
	var picture:=TextureRect.new()
	picture.texture=item_icon(row.definition)
	picture.expand_mode=TextureRect.EXPAND_IGNORE_SIZE
	picture.stretch_mode=TextureRect.STRETCH_KEEP_ASPECT_CENTERED
	picture.custom_minimum_size=Vector2(50,50)
	picture.size=Vector2(50,50)
	picture.mouse_filter=Control.MOUSE_FILTER_IGNORE
	source.set_drag_preview(picture)
	return {"id":row.id,"slot":row.slot}

func drag_slot(_position:Vector2,slot:int)->Variant:
	for row in inventory.get("items",[]):
		if row.slot==slot:return drag_preview(row,slots[slot])
	return null

func drag_item(_position:Vector2,id:int,source:Control)->Variant:
	var row:=item_by_id(id)
	if row.is_empty() or row.slot!=-2 or row.target_slot<0:return null
	return drag_preview(row,source)

func can_drop_slot(_position:Vector2,data:Variant,slot:int)->bool:
	var row:=dragged_item(data)
	return not row.is_empty() and row.slot==-2 and row.target_slot==slot

func drop_slot(position:Vector2,data:Variant,slot:int)->void:
	if can_drop_slot(position,data,slot):
		equip_requested.emit(int(data.id),slot)

func can_drop_bag(_position:Vector2,data:Variant)->bool:
	var row:=dragged_item(data)
	return not row.is_empty() and row.slot>=0

func drop_bag(position:Vector2,data:Variant)->void:
	if can_drop_bag(position,data):
		unequip_requested.emit(int(data.slot))

func select_filter(index:int)->void:
	active_filter=index
	scroll.scroll_vertical=0
	draw_items()

func draw_resources(state:Dictionary)->void:
	var values:Array=[state.attributes.health,state.berries,state.friendship,state.shop.gold,state.seeds]
	for i in resources.size(): resources[i].text=str(int(values[i]))

func draw_inventory(data:Dictionary)->void:
	if inventory==data:return
	inventory=data
	for i in slots.size():
		slot_images[i].texture=slot_icon(i)
		slot_images[i].self_modulate=Color.WHITE
		slots[i].tooltip_text=SLOT_NAMES[i]+"：空"
		slots[i].add_theme_stylebox_override("panel",NautilusTheme.box(Color("#f6ebd5"),10,8))
	for row in data.items:
		if row.slot<0:continue
		slot_images[row.slot].texture=item_icon(row.definition)
		slot_images[row.slot].self_modulate=Color.WHITE
		slots[row.slot].tooltip_text=SLOT_NAMES[row.slot]+"："+row.name+" · 拖回背包卸下"
		slots[row.slot].add_theme_stylebox_override("panel",NautilusTheme.box(Color("#e6edcf"),10,8,Color("#b6ca97")))
	draw_items()

func slot_icon(slot:int)->Texture2D:
	return NautilusTheme.item_texture(SLOT_ICONS[slot])

func item_icon(definition:String)->Texture2D:
	return NautilusTheme.item_texture(ITEM_ICONS.get(definition.trim_prefix("nautilus_"),"item_unknown"))

func draw_items()->void:
	for cell in items.get_children():
		items.remove_child(cell)
		cell.queue_free()
	if inventory.is_empty():return
	for row in inventory.items:
		if row.slot>=0:continue
		var category:int={"armor":1,"resource":2,"seed":2,"food":3,"weapon":4}.get(row.category,5)
		if active_filter!=0 and active_filter!=category:continue
		var cell:=Button.new()
		cell.custom_minimum_size=Vector2(0,72)
		cell.size_flags_horizontal=SIZE_EXPAND_FILL
		cell.tooltip_text=row.name+" ×"+str(row.quantity)
		cell.icon=item_icon(row.definition)
		cell.vertical_icon_alignment=VERTICAL_ALIGNMENT_TOP
		cell.icon_alignment=HORIZONTAL_ALIGNMENT_CENTER
		cell.add_theme_constant_override("icon_max_width",36)
		# 图标保留原色，避免主题将彩色物品染成白色或绿色。
		for state in ["normal","hover","pressed","focus","hover_pressed","disabled"]:
			cell.add_theme_color_override("icon_"+state+"_color",Color.WHITE)
		cell.text="×"+str(row.quantity)
		if row.slot==-2 and row.target_slot>=0:
			cell.tooltip_text+=" · 拖到装备槽"
			cell.mouse_default_cursor_shape=Control.CURSOR_DRAG
			cell.set_drag_forwarding(drag_item.bind(row.id,cell),can_drop_bag,drop_bag)
		else:
			cell.set_drag_forwarding(Callable(),can_drop_bag,drop_bag)
		items.add_child(cell)
	var count:int=inventory.slots+inventory.tool_slots if active_filter==0 else maxi(10,ceili(items.get_child_count()/5.0)*5)
	var empty:=NautilusTheme.box(Color("#e9ddc8"),10,0)
	while items.get_child_count()<count:
		var cell:=Panel.new()
		cell.custom_minimum_size=Vector2(0,72)
		cell.size_flags_horizontal=SIZE_EXPAND_FILL
		cell.add_theme_stylebox_override("panel",empty)
		cell.set_drag_forwarding(Callable(),can_drop_bag,drop_bag)
		items.add_child(cell)
