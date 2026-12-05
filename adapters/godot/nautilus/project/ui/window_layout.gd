extends RefCounted

const PATH:="user://window-layout.cfg"
var settings:=ConfigFile.new()
var changed:=false

func _init()->void:
	if DisplayServer.get_name()!="headless" and FileAccess.file_exists(PATH):
		var err:=settings.load(PATH)
		if err!=OK:
			settings.clear()
			push_warning("无法读取窗口尺寸："+error_string(err))

func saved_size(section:String,fallback:Vector2i,minimum:Vector2i,limit:Vector2i)->Vector2i:
	var value:Variant=settings.get_value(section,"size",fallback)
	if not value is Vector2i or value.x<=0 or value.y<=0:value=fallback
	return Vector2i(value).max(minimum).min(limit.max(minimum))

func track(window:Window,section:String)->void:
	if DisplayServer.get_name()=="headless":return
	var maximized:bool=settings.get_value(section,"maximized",false)==true
	if maximized and window.mode==Window.MODE_WINDOWED:window.mode=Window.MODE_MAXIMIZED
	window.size_changed.connect(remember.bind(window,section))
	window.focus_exited.connect(remember.bind(window,section))

func remember(window:Window,section:String)->void:
	if not window.visible:return
	if window.mode not in [Window.MODE_WINDOWED,Window.MODE_MAXIMIZED]:return
	# 最大化期间保留普通窗口的尺寸，恢复窗口时仍能回到原来的宽高。
	if window.mode==Window.MODE_WINDOWED and window.size.x>0 and window.size.y>0:
		settings.set_value(section,"size",window.size)
	settings.set_value(section,"maximized",window.mode==Window.MODE_MAXIMIZED)
	changed=true

func save()->void:
	if not changed:return
	var err:=settings.save(PATH)
	if err!=OK:push_warning("无法保存窗口尺寸："+error_string(err))
