extends SceneTree

func _initialize()->void:
	call_deferred("run")

func run()->void:
	var client=load("res://lan/client.tscn").instantiate()
	root.add_child(client)
	client.join_server("127.0.0.1",int(OS.get_environment("LAN_PORT")),OS.get_environment("LAN_CODE"))
	var until:=Time.get_ticks_msec()+30000
	var moved:=false
	while Time.get_ticks_msec()<until:
		await process_frame
		if client.latest.is_empty() or not client.latest.teammate:continue
		var guest:bool=client.latest.seat==2
		if guest and not moved:
			client.next_input=Time.get_ticks_msec()+650
			client.send("I","1 0 0 0 0")
			moved=true
		var index:int=0 if guest else client.view.actors.size()-1
		var model:Node3D=client.view.actors[index]
		if model.global_position.z < -0.3 and client.marker.visible:
			print("LAN_OK ",int(client.latest.seat))
			await create_timer(1.5).timeout
			quit(0)
			return
	push_error("双人场景或远端移动未同步")
	quit(1)
