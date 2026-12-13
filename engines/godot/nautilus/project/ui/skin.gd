extends RefCounted
# 原生 Godot 控件共用的色板、图集和卡片样式。
const INK:=Color("#294036")
const GREEN:=Color("#326341")
const CREAM:=Color("#fff5e5")
const EDGE:=Color("#e3d5ba")
const ACTIVE:=Color("#d6e3b3")
const ATLAS:=preload("res://ui/icons.svg")
const SYMBOLS:="star food tool_filter more health stamina attack defense speed bag coin berry seed friendship wood stone tool steel bench cabin grid head chest legs feet ring hand resource person close"
# 独立图标不能在脚本编译期 preload：增量构建可能尚未生成新 SVG 的导入缓存。
const ITEM_NAMES=["warehouse","farmland","furnace","spirit_herb","healing_pill","construction_hammer","berry","seed","wood","stone","tool","steel","bench","cabin","gear_sword","gear_axe","gear_bow","gear_shield","gear_helmet","gear_chest","gear_leggings","gear_boots","gear_ring","gear_vest","slot_main_hand","slot_off_hand","slot_head","slot_chest","slot_legs","slot_feet","slot_ring","item_unknown"]
static var textures:Dictionary={}
static var item_textures:Dictionary={}

static func load_item_texture(path:String)->Texture2D:
	# 开发目录优先直接解码源 SVG，不依赖 .godot/imported 缓存；只在首次使用时执行。
	if FileAccess.file_exists(path):
		var pixels:=Image.new()
		if pixels.load_svg_from_string(FileAccess.get_file_as_string(path))==OK and not pixels.is_empty() and pixels.get_used_rect().get_area()>0:
			return ImageTexture.create_from_image(pixels)
	# 导出包使用 Godot 已导入的纹理资源；all_resources 会包含这些 SVG。
	if ResourceLoader.exists(path,"Texture2D"):
		return ResourceLoader.load(path,"Texture2D") as Texture2D
	return null

static func item_texture(id:String)->Texture2D:
	if id not in ITEM_NAMES:id="item_unknown"
	if not item_textures.has(id):
		var path:="res://ui/item_icons/"+id+".svg"
		var texture:=load_item_texture(path)
		if texture==null:
			push_warning("装备图标缺失："+path+"；请重新构建 Godot 工程。")
			# 缺失单个表现资源时仍可启动游戏，不使公共 UI 脚本编译失败。
			texture=item_texture("item_unknown") if id!="item_unknown" else icon("resource")
		item_textures[id]=texture
	return item_textures[id]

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
