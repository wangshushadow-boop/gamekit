extends VBoxContainer
const NautilusTheme=preload("res://ui/skin.gd")
const SLOT_ICONS=["hand","defense","head","chest","legs","feet","ring"]
const SLOT_NAMES=["主手","副手","头部","身体","腿部","脚部","戒指"]
const FILTERS=["全部","防具","材料及种子","食物","武器及工具","其他"]
const ITEM_ICONS={"berry":"berry","seed":"seed","wood":"wood","stone":"stone","tool":"tool","steel_tool":"steel","bench":"bench","cabin":"cabin","sword":"attack","axe":"tool_filter","bow":"tool_filter","shield":"defense","helmet":"head","chest":"chest","leggings":"legs","boots":"feet","ring":"ring","leather_vest":"chest"}
signal equip_requested(item_id:int)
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
		var image:=NautilusTheme.picture(SLOT_ICONS[slot],28,Color("#b8aa90"))
		tile.add_child(image)
		tile.mouse_filter=Control.MOUSE_FILTER_STOP
		tile.gui_input.connect(slot_input.bind(slot))
		slot_images[slot]=image

func slot_input(event:InputEvent,slot:int)->void:
	if event is InputEventMouseButton and event.pressed and event.button_index==MOUSE_BUTTON_LEFT:
		for row in inventory.get("items",[]):
			if row.slot==slot:
				unequip_requested.emit(slot)
				slots[slot].accept_event()
				return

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
		slot_images[i].texture=NautilusTheme.icon(SLOT_ICONS[i])
		slot_images[i].self_modulate=Color("#b8aa90")
		slots[i].tooltip_text=SLOT_NAMES[i]+"：空"
		slots[i].add_theme_stylebox_override("panel",NautilusTheme.box(Color("#f6ebd5"),10,8))
	for row in data.items:
		if row.slot<0:continue
		slot_images[row.slot].texture=item_icon(row.definition)
		slot_images[row.slot].self_modulate=Color.WHITE
		slots[row.slot].tooltip_text=SLOT_NAMES[row.slot]+"："+row.name+" · 点击卸下"
		slots[row.slot].add_theme_stylebox_override("panel",NautilusTheme.box(Color("#e6edcf"),10,8,Color("#b6ca97")))
	draw_items()

func item_icon(definition:String)->Texture2D:
	return NautilusTheme.icon(ITEM_ICONS.get(definition.trim_prefix("nautilus_"),"resource"))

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
		cell.add_theme_constant_override("icon_max_width",32)
		cell.text="×"+str(row.quantity)
		if row.slot==-2 and row.category in ["weapon","armor","accessory"]:
			cell.tooltip_text+=" · 点击装备"
			cell.pressed.connect(equip_requested.emit.bind(row.id))
		items.add_child(cell)
	var count:int=inventory.slots+inventory.tool_slots if active_filter==0 else maxi(10,ceili(items.get_child_count()/5.0)*5)
	var empty:=NautilusTheme.box(Color("#e9ddc8"),10,0)
	while items.get_child_count()<count:
		var cell:=Panel.new()
		cell.custom_minimum_size=Vector2(0,72)
		cell.size_flags_horizontal=SIZE_EXPAND_FILL
		cell.add_theme_stylebox_override("panel",empty)
		items.add_child(cell)
