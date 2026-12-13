extends SceneTree

# 测试只操作真实客户端的界面和输入，成功条件读取服务端回执与后续帧。
var client
var role:=OS.get_environment("LAN_CHARACTER")
var panel
var routes:Array=[]
var destinations:Array=[]
var phase:="连接"

func _initialize()->void:
	call_deferred("run")

func make_client():
	return load("res://lan/client.tscn").instantiate()

func run()->void:
	client=make_client()
	root.add_child(client)
	panel=client.menu.operations
	client.menu.character_name.text=role
	if not client.load_identity():
		quit(1)
		return
	client.join_server("127.0.0.1",int(OS.get_environment("LAN_PORT")),OS.get_environment("LAN_CODE"))
	var ok:bool=await until(func():return not client.latest.is_empty())
	if ok:
		routes=client.latest.routes
		destinations=client.latest.destinations
		ok=await until(func():return not panel.rows.is_empty())
	if ok:
		var signal_path:=OS.get_environment("LAN_READY")
		if not signal_path.is_empty():
			var ready:=FileAccess.open(signal_path,FileAccess.WRITE)
			if not ready:
				quit(1)
				return
			ready.store_64(int(client.latest.player_id))
			ready.close()
		ok=await play()
	if not ok:
		print("流程失败 ",role," ",phase," ",client.menu.status.text," ",client.assets.notice)
		for row in panel.rows:print(row.title," ",row.args," ",row.detail)
	else:print("JOURNEY_OK ",role)
	client.stop("验收结束")
	quit(0 if ok else 1)

func until(condition:Callable,timeout:=12000)->bool:
	var deadline:=Time.get_ticks_msec()+timeout
	while Time.get_ticks_msec()<deadline and client.deadline:
		if condition.call():return true
		await process_frame
	return false

func city()->bool:
	for route in routes:
		if route.city:return await travel("0 %d"%route.instance_id)
	return false

func asset(kind:String,args:String)->bool:
	phase=kind+" "+args
	var serial:=int(client.latest.asset_seq)+1
	client.menu.asset_requested.emit(kind,args)
	return await receipt(serial)

func receipt(serial:int)->bool:
	if client.assets.pending!=serial:return false
	if not await until(func():return client.assets.pending==0):return false
	return int(client.latest.asset_reply_serial)==serial and int(client.latest.asset_reply_result)==0 and int(client.latest.asset_seq)==serial

func travel(destination:String)->bool:
	phase="旅行 "+destination
	var epoch:=int(client.latest.epoch)
	client.menu.travel_requested.emit(destination)
	return await until(func():return int(client.latest.epoch)>epoch and not client.assets.travel_command and not panel.rows.is_empty())

func option(prefix:Array)->Dictionary:
	for row in panel.rows:
		if row.args.size()<prefix.size():continue
		var match_prefix:=true
		for i in prefix.size():
			if int(row.args[i])!=int(prefix[i]):match_prefix=false
		if match_prefix:return row
	return {}

func choose(prefix:Array)->bool:
	phase="等待选项 "+str(prefix)
	if not await until(func():return not option(prefix).is_empty()):return false
	var row:=option(prefix)
	phase=row.title
	print(role," · ",phase," ",row.args)
	if not client.menu.business_center.visible:client.menu.business_button.pressed.emit()
	panel.tabs.current_tab=panel.groups.find(row.group)
	for i in panel.choices.item_count:
		if panel.choices.get_item_metadata(i)!=row:continue
		panel.choices.select(i)
		panel.choices.item_selected.emit(i)
		var serial:=int(client.latest.asset_seq)+1
		if panel.execute.disabled:return false
		panel.execute.pressed.emit()
		if row.confirm:
			if not panel.confirm.is_visible_in_tree() or panel.confirm.disabled:return false
			panel.confirm.pressed.emit()
		return await receipt(serial)
	return false

func play()->bool:
	var home:=int(client.latest.planet_id)
	var instance:=int(client.latest.instance_id)
	for route in routes:
		if int(route.scene_kind)!=2:continue
		if not await travel("0 %d"%route.instance_id):return false
		if not await choose([1,home,instance]):return false
		return int(client.latest.instance_id)==instance and int(client.latest.planet_id)==home
	return false
