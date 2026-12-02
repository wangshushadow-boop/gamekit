extends RefCounted
# 原生 Godot 控件共用的色板、图集和卡片样式。
const INK:=Color("#294036")
const GREEN:=Color("#326341")
const CREAM:=Color("#fff5e5")
const EDGE:=Color("#e3d5ba")
const ACTIVE:=Color("#d6e3b3")
const ATLAS:=preload("res://ui/icons.svg")
const SYMBOLS:="star food tool_filter more health stamina attack defense speed bag coin berry seed friendship wood stone tool steel bench cabin grid head chest legs feet ring hand resource person close"
# 物品与槽位使用独立纹理，显式预载保证导出时包含全部资源。
const ITEM_TEXTURES={
	"berry":preload("res://ui/item_icons/berry.svg"),
	"seed":preload("res://ui/item_icons/seed.svg"),
	"wood":preload("res://ui/item_icons/wood.svg"),
	"stone":preload("res://ui/item_icons/stone.svg"),
	"tool":preload("res://ui/item_icons/tool.svg"),
	"steel":preload("res://ui/item_icons/steel.svg"),
	"bench":preload("res://ui/item_icons/bench.svg"),
	"cabin":preload("res://ui/item_icons/cabin.svg"),
	"gear_sword":preload("res://ui/item_icons/gear_sword.svg"),
	"gear_axe":preload("res://ui/item_icons/gear_axe.svg"),
	"gear_bow":preload("res://ui/item_icons/gear_bow.svg"),
	"gear_shield":preload("res://ui/item_icons/gear_shield.svg"),
	"gear_helmet":preload("res://ui/item_icons/gear_helmet.svg"),
	"gear_chest":preload("res://ui/item_icons/gear_chest.svg"),
	"gear_leggings":preload("res://ui/item_icons/gear_leggings.svg"),
	"gear_boots":preload("res://ui/item_icons/gear_boots.svg"),
	"gear_ring":preload("res://ui/item_icons/gear_ring.svg"),
	"gear_vest":preload("res://ui/item_icons/gear_vest.svg"),
	"slot_main_hand":preload("res://ui/item_icons/slot_main_hand.svg"),
	"slot_off_hand":preload("res://ui/item_icons/slot_off_hand.svg"),
	"slot_head":preload("res://ui/item_icons/slot_head.svg"),
	"slot_chest":preload("res://ui/item_icons/slot_chest.svg"),
	"slot_legs":preload("res://ui/item_icons/slot_legs.svg"),
	"slot_feet":preload("res://ui/item_icons/slot_feet.svg"),
	"slot_ring":preload("res://ui/item_icons/slot_ring.svg"),
	"item_unknown":preload("res://ui/item_icons/item_unknown.svg")
}
static var textures:Dictionary={}

static func item_texture(id:String)->Texture2D:
	return ITEM_TEXTURES.get(id,ITEM_TEXTURES["item_unknown"])

static func icon(id:String)->AtlasTexture:
	if not textures.has(id):
		var index:=SYMBOLS.split(" ").find(id)
		assert(index>=0,"未知图标："+id)
		var texture:=AtlasTexture.new()
		texture.atlas=ATLAS
		texture.region=Rect2((index%8)*64,floori(index/8.0)*64,64,64)
		texture.filter_clip=true
		textures[id]=texture
	return textures[id]

static func box(fill:Color,radius:int=12,padding:int=8,border:Color=EDGE,shadow:int=0)->StyleBoxFlat:
	var style:=StyleBoxFlat.new()
	style.bg_color=fill
	style.set_corner_radius_all(radius)
	style.set_border_width_all(1)
	style.border_color=border
	for side in [SIDE_LEFT,SIDE_TOP,SIDE_RIGHT,SIDE_BOTTOM]:
		style.set_content_margin(side,padding)
	style.shadow_size=shadow
	style.shadow_offset=Vector2(0,shadow*.5)
	style.shadow_color=Color("#172d4633")
	return style

static func theme()->Theme:
	var result:=Theme.new()
	for type in ["Button","Label","LineEdit","ItemList","SpinBox"]:
		result.set_color("font_color",type,INK)
	for state in ["hover","pressed","focus","hover_pressed"]:
		result.set_color("font_"+state+"_color","Button",GREEN)
	result.set_stylebox("normal","Button",box(Color("#fffaf0")))
	result.set_stylebox("hover","Button",box(Color("#eaf1db"),12,8,GREEN))
	result.set_stylebox("pressed","Button",box(ACTIVE,12,8,GREEN))
	result.set_stylebox("hover_pressed","Button",box(ACTIVE,12,8,GREEN))
	result.set_stylebox("normal","LineEdit",box(Color.WHITE,7,6))
	result.set_stylebox("panel","PanelContainer",box(CREAM,18,12,Color("#fffdf0"),5))
	result.set_stylebox("panel","TabContainer",box(CREAM,0,10,CREAM))
	result.set_stylebox("panel","ItemList",box(Color("#fffaf0")))
	return result

static func picture(id:String,pixels:int,tint:Color=Color.WHITE)->TextureRect:
	var image:=TextureRect.new()
	image.texture=icon(id)
	image.custom_minimum_size=Vector2.ONE*pixels
	image.expand_mode=TextureRect.EXPAND_IGNORE_SIZE
	image.stretch_mode=TextureRect.STRETCH_KEEP_ASPECT_CENTERED
	image.self_modulate=tint
	image.mouse_filter=Control.MOUSE_FILTER_IGNORE
	return image

static func label(value:String,pixels:int)->Label:
	var node:=Label.new()
	node.text=value
	node.add_theme_font_size_override("font_size",pixels)
	node.horizontal_alignment=HORIZONTAL_ALIGNMENT_CENTER
	return node

static func metric(parent:Control,symbol:String,title:String,tint:Color)->Label:
	var row:=HBoxContainer.new()
	row.tooltip_text=title
	row.size_flags_horizontal=Control.SIZE_EXPAND_FILL
	parent.add_child(row)
	row.add_child(picture(symbol,21,tint))
	var value:=label("",17)
	value.size_flags_horizontal=Control.SIZE_EXPAND_FILL
	row.add_child(value)
	return value
