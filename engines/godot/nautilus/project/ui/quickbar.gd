extends HBoxContainer

const NautilusTheme=preload("res://ui/skin.gd")
# 快捷栏直接绑定物品实例，名称/图标/能力均来自目录描述。
signal bind_requested(slot:int,item_id:int)
signal swap_requested(first:int,second:int)
var inventory
var tiles:Array[Panel]=[]
var icons:Array[TextureRect]=[]
var keys:Array[Label]=[]
var skills:=Label.new()
var assigned:=PackedInt64Array([0,0,0,0])
var editing:=false
var last_layout:Array=[]

func _ready()->void:
	mouse_filter=MOUSE_FILTER_IGNORE
	add_theme_constant_override("separation",5)
	for i in range(4):
		var tile:=Panel.new()
		tile.custom_minimum_size=Vector2(51,51)
		add_child(tile)
		tiles.append(tile)
		var icon:=TextureRect.new()
		icon.expand_mode=TextureRect.EXPAND_IGNORE_SIZE
		icon.stretch_mode=TextureRect.STRETCH_KEEP_ASPECT_CENTERED
		icon.mouse_filter=MOUSE_FILTER_IGNORE
		tile.add_child(icon)
		icon.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
		icon.offset_left=9
		icon.offset_right=-5
		icon.offset_top=7
		icon.offset_bottom=-5
		icons.append(icon)
		var key:=Label.new()
		key.position=Vector2(4,0)
		key.mouse_filter=MOUSE_FILTER_IGNORE
		key.add_theme_font_size_override("font_size",12)
		key.add_theme_color_override("font_color",Color.WHITE)
		key.add_theme_constant_override("outline_size",3)
		tile.add_child(key)
		keys.append(key)
		tile.set_drag_forwarding(drag_slot.bind(i),can_drop.bind(i),drop.bind(i))
		tile.gui_input.connect(slot_input.bind(i))
	skills.mouse_filter=MOUSE_FILTER_IGNORE
	skills.vertical_alignment=VERTICAL_ALIGNMENT_CENTER
	skills.add_theme_stylebox_override("normal",NautilusTheme.box(Color("#21362fea"),9,6,Color("#708579")))
	skills.add_theme_color_override("font_color",NautilusTheme.CREAM)
	skills.add_theme_font_size_override("font_size",13)
	add_child(skills)

func key_name(bindings:Dictionary,action:String)->String:
	var options:Array=bindings.get(action,[])
	if options.is_empty():return "—"
	var raw:=str(options[0])
	return {"MouseLeft":"左键","MouseRight":"右键","MouseMiddle":"中键"}.get(raw,raw.trim_prefix("Digit").trim_prefix("Key"))

func render(state:Dictionary,guard:bool,bindings:Dictionary,edit:bool)->void:
	var narrow:=get_viewport_rect().size.x<650
	var layout:Array=[state.slots,state.held_item,state.off_hand_item,state.pending_item,state.slot_info,state.primary_binding,state.secondary_binding,guard,bindings,edit,narrow]
	if layout==last_layout:return
	last_layout=layout.duplicate(true)
	assigned=state.slots
	editing=edit
	for i in range(4):
		var item:=assigned[i]
		var info:Dictionary=state.slot_info[i]
		var selected:bool=item>0 and (item==int(state.held_item) or item==int(state.off_hand_item))
		var waiting:bool=item>0 and item==int(state.pending_item)
		var border:=Color("#f2c765") if selected else (Color("#b6d499") if waiting else Color("#778474"))
		var style:=NautilusTheme.box(Color("#495741") if selected else Color("#27372fe8"),8,0,border)
		style.set_border_width_all(3 if selected else (2 if waiting else 1))
		tiles[i].add_theme_stylebox_override("panel",style)
		tiles[i].mouse_filter=MOUSE_FILTER_STOP if edit else MOUSE_FILTER_IGNORE
		tiles[i].tooltip_text="%s #%d · 拖动换位，右键清空"%[info.name,item] if item else "拖入手持装备或工具"
		icons[i].texture=NautilusTheme.item_texture(str(info.get("icon","item_unknown"))) if item else null
		keys[i].text=key_name(bindings,"quickslot_"+str(i+1))
	var hints:=PackedStringArray()
	for action in ["primary_action","secondary_action"]:
		var binding:Dictionary=state.primary_binding if action=="primary_action" else state.secondary_binding
		var info:Dictionary=binding.get("info",{})
		var key:=key_name(bindings,action)
		if int(binding.get("gear",0))==0xffffffff:
			hints.append(key+" 出拳" if action=="primary_action" else "按住"+key+" 护胸")
			continue
		match int(binding.get("kind",0)):
			1:
				if bool(info.get("projectile",false)):hints.append("按住"+key+" 拉弓，松开发射")
				else:
					hints.append(key+(" 采集" if bool(info.get("gather",false)) else " 轻击"))
					if bool(info.get("heavy",false)):hints.append("长按"+key+" 重击")
			2:hints.append(key+" 格挡")
			3:hints.append(key+" 瞄准")
	skills.text="拖入手持装备 · 右键清空" if edit else (" · " if not narrow else "\n").join(hints)
	skills.visible=not narrow if edit else not hints.is_empty()

func slot_input(event:InputEvent,index:int)->void:
	if editing and event is InputEventMouseButton and event.pressed and event.button_index==MOUSE_BUTTON_RIGHT:
		if inventory.blocked or not assigned[index]:return
		bind_requested.emit(index,0)
		tiles[index].accept_event()

func drag_slot(_pos:Vector2,index:int)->Variant:
	if not editing or inventory.blocked or assigned[index]==0:return null
	var preview:=TextureRect.new()
	preview.texture=icons[index].texture
	preview.expand_mode=TextureRect.EXPAND_IGNORE_SIZE
	preview.custom_minimum_size=Vector2(44,44)
	tiles[index].set_drag_preview(preview)
	return {"quickslot":index,"item_id":assigned[index]}

func can_drop(_pos:Vector2,data:Variant,index:int)->bool:
	if not editing or inventory.blocked or not data is Dictionary:return false
	if data.has("quickslot"):
		var source:=int(data.quickslot)
		return source!=index and source>=0 and source<4 and assigned[source]!=0 and assigned[source]==data.get("item_id",0)
	var row:Dictionary=inventory.dragged_item(data)
	return not row.is_empty() and int(row.target_slot) in [0,1] and assigned[index]!=row.id

func drop(pos:Vector2,data:Variant,index:int)->void:
	if not can_drop(pos,data,index):return
	if data.has("quickslot"):swap_requested.emit(int(data.quickslot),index)
	else:
		var row:Dictionary=inventory.dragged_item(data)
		bind_requested.emit(index,int(row.id))
