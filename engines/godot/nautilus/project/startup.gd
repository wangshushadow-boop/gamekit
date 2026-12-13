extends Node

const Discovery=preload("res://network/world_discovery.gd")
var server:Discovery

func _ready()->void:
	var args:=OS.get_cmdline_user_args()
	if "--server" in args:
		# 无窗口入口只管理局域网连接；星球、物理和存档由独立的 Jolt 进程维护。
		server=Discovery.new()
		server.notice.connect(func(message):print(message))
		server.failed.connect(func(message):printerr(message);get_tree().quit(1))
		server.start_server()
		return
	set_process(false)
	get_tree().change_scene_to_file.call_deferred("res://lan/client.tscn")

func _process(_dt:float)->void:
	if server:server.poll(true)

func _exit_tree()->void:
	if server:server.close()
