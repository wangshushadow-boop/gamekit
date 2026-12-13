extends SceneTree

func _initialize()->void:
	run.call_deferred()

func run()->void:
	var client=load("res://lan/client.tscn").instantiate()
	root.add_child(client)
	client.menu.character_name.text="RTC Godot"
	if not client.load_identity():
		quit(1)
		return
	client.join_server("127.0.0.1",int(OS.get_environment("LAN_PORT")),OS.get_environment("LAN_OWNER"))
	var end:=Time.get_ticks_msec()+45000
	var origin:=Vector3.ZERO
	var sync:=OS.get_environment("RTC_TEST_DONE")
	var moved:=false
	while Time.get_ticks_msec()<end:
		await process_frame
		if moved and FileAccess.file_exists(OS.get_environment("RTC_TEST_DONE")):
			client.stop("验证完成")
			print("Godot cross-client check passed")
			quit(0)
			return
		if not client.deadline:break
		if client.markers.size()!=1:continue
		var id:int=client.markers.keys()[0]
		var position:Vector3=client.markers[id].global_position
		if origin==Vector3.ZERO:
			origin=position
			FileAccess.open(sync+".ready",FileAccess.WRITE).store_8(1)
			print("Godot observes remote ",id," self ",client.latest.self)
		if Vector2(origin.x-position.x,origin.z-position.z).length()>.35 and not moved:
			moved=true
			FileAccess.open(sync+".observed",FileAccess.WRITE).store_8(1)
			print("Godot observed browser movement")
			var key:=InputEventKey.new()
			key.physical_keycode=KEY_D
			key.pressed=true
			root.push_input(key,true)
	printerr("Godot cross-client check failed: ",client.menu.status.text)
	quit(1)
