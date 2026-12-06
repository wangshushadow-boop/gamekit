extends RefCounted
# 使用引擎原生光标，不创建每帧跟随鼠标的场景节点。
const SHAPES=[
	["arrow",Input.CURSOR_ARROW,Vector2(3,2)],
	["point",Input.CURSOR_POINTING_HAND,Vector2(12,3)],
	["grab",Input.CURSOR_DRAG,Vector2(15,15)],
	["grabbing",Input.CURSOR_MOVE,Vector2(15,15)],
	["grabbing",Input.CURSOR_CAN_DROP,Vector2(15,15)]
]
static var textures:Dictionary={}

static func texture(name_text:String)->Texture2D:
	if not textures.has(name_text):
		var path:="res://ui/cursors/"+name_text+".svg"
		var result:Texture2D
		# 增量构建时直接解码源 SVG，导出包则读取已导入纹理。
		if FileAccess.file_exists(path):
			var pixels:=Image.new()
			if pixels.load_svg_from_string(FileAccess.get_file_as_string(path))==OK and not pixels.is_empty():
				result=ImageTexture.create_from_image(pixels)
		if result==null and ResourceLoader.exists(path,"Texture2D"):
			result=ResourceLoader.load(path,"Texture2D") as Texture2D
		if result!=null:textures[name_text]=result
		else:push_warning("光标资源缺失："+path)
	return textures.get(name_text)

static func install()->void:
	for row in SHAPES:
		var image:=texture(row[0])
		# 无窗口环境只验证纹理；真正的窗口使用 OS 原生光标。
		if image!=null and DisplayServer.get_name()!="headless":
			Input.set_custom_mouse_cursor(image,row[1],row[2])

static func uninstall()->void:
	if DisplayServer.get_name()!="headless":
		for row in SHAPES:Input.set_custom_mouse_cursor(null,row[1])
	textures.clear()

static func mark_buttons(node:Node)->void:
	# 普通按钮使用指向手势；已有拖动或文本光标保持原样。
	if node is BaseButton and node.mouse_default_cursor_shape==Control.CURSOR_ARROW:
		node.mouse_default_cursor_shape=Control.CURSOR_POINTING_HAND
	for child in node.get_children():mark_buttons(child)
