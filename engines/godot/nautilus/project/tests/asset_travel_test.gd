extends SceneTree

# 两次独立启动共用临时角色档案和服务端存档，覆盖在副本直接登录的首帧。
func _initialize()->void:
	create_timer(45.0).timeout.connect(func():quit(1))
	call_deferred("run")

func reconnect(client)->bool:
	var before:Dictionary=client.latest
	var path:String=client.assets.path
	client.peer.close()
	while client.deadline:await process_frame
	if not client.reconnect_button.is_visible_in_tree() or not client.latest.is_empty():return false
	if client.sequence or client.local_space or client.assets.pending or client.assets.travel_command:return false
	# 修改登录框不能替换重连目标；由服务端重新决定场景和实体编号。
	client.menu.character_name.text="another-character"
	client.reconnect_button.pressed.emit()
	while client.deadline and (client.latest.is_empty() or client.assets.pending):await process_frame
	if not client.deadline or client.reconnect_button.is_visible_in_tree() or client.assets.path!=path:return false
	for key in ["world_id","player_id","universe_id","instance_id","scene_kind","asset_seq"]:
		if client.latest[key]!=before[key]:return false
	return not FileAccess.file_exists(path)

func run()->void:
	var client=load("res://lan/client.tscn").instantiate()
	root.add_child(client)
	client.menu.character_name.text="asset-travel"
	if not client.load_identity():
		quit(1)
		return
	client.join_server("127.0.0.1",int(OS.get_environment("LAN_PORT")),OS.get_environment("LAN_CODE"))
	var returning:=OS.get_environment("LAN_RETURN")=="1"
	var deadline:=Time.get_ticks_msec()+35000
	var stage:=0
	var gold:=0
	var source:Dictionary={}
	while Time.get_ticks_msec()<deadline:
		await process_frame
		if not client.deadline:break
		var frame:Dictionary=client.latest
		if frame.is_empty():continue
		if client.assets.path.is_empty():break
		if stage==0:
			if returning:
				if int(frame.scene_kind)!=3:break
				if client.assets.pending:continue
				if int(frame.asset_reply_result)!=16 or int(frame.asset_seq)!=0:break
				client.send("V","%d 22 0"%frame.universe_id)
			else:
				if int(frame.scene_kind)!=0:break
				source={"world_id":str(frame.world_id),"universe_id":int(frame.universe_id),"instance_id":int(frame.instance_id),"serial":1,"kind":"J","args":"7"}
				for i in range(client.menu.destinations.item_count):
					if client.menu.destinations.get_item_text(i).begins_with("副本"):
						client.send("V","%d %s"%[frame.universe_id,client.menu.destinations.get_item_metadata(i)])
						break
				client.send_asset("C","3")
				if not client.assets.travel_command or client.assets.pending or FileAccess.file_exists(client.assets.path):break
			stage=1
		elif stage==1:
			if client.assets.travel_command:continue
			if not returning:
				if int(frame.scene_kind)!=3:break
				if not await reconnect(client) or not client.local_space:break
				# 模拟断线前未获确认的旧地表请求，恢复后不得在副本执行。
				if not client.assets.persist_pending(source):break
				stage=3
			else:
				if int(frame.scene_kind)!=0 or FileAccess.file_exists(client.assets.path):break
				gold=int(frame.gold)
				client.send_asset("J","7")
				client.send("V","%d 22 0"%frame.universe_id)
				if not client.assets.pending or client.assets.travel_command:break
				stage=2
		elif stage==2:
			if client.assets.pending:continue
			if int(frame.asset_seq)!=1 or int(frame.asset_reply_result)!=0 or int(frame.gold)>=gold:break
			if FileAccess.file_exists(client.assets.path):break
			# 模拟服务端已扣款、客户端未清理请求便断线。重连只取回回执。
			var record:={"world_id":frame.world_id,"universe_id":frame.universe_id,"instance_id":frame.instance_id,"serial":1,"kind":"J","args":"7"}
			if not client.assets.persist_pending(record) or not await reconnect(client):break
			if client.latest.gold!=frame.gold or int(client.latest.asset_reply_result)!=0:break
			stage=3
		if stage==3:
			client.stop("完成")
			if client.reconnect_button.visible:break
			print("ASSET_TRAVEL_OK returning=",returning)
			quit(0)
			return
	print("资产旅行失败 ",stage," ",client.menu.status.text)
	quit(1)
