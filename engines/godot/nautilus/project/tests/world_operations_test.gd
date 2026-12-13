extends SceneTree

const ClientMenu=preload("res://ui/client_menu.gd")
const AssetRequests=preload("res://network/asset_requests.gd")

func _initialize()->void:
	run.call_deferred()

func check(ok:bool,message:String)->bool:
	if not ok:
		push_error(message)
		quit(1)
	return ok

func run()->void:
	var menu:=ClientMenu.new()
	root.add_child(menu)
	var panel:=menu.operations
	var sent:Array[String]=[]
	menu.asset_requested.connect(func(kind,args):sent.append(kind+" "+args))
	menu.refresh_destinations({"scene_kind":1,"routes":[],"destinations":[]})
	menu.show_space({"scene_kind":1,"instance_id":3,"online_count":2,"result":0},"")
	var status:={"group":"世界","title":"当前位置","detail":"太空","args":[],"confirm":false}
	var home:={"group":"世界","title":"返回家园","detail":"返回星球 22","args":[1,22,3],"confirm":false}
	var buy:={"group":"星球","title":"购买星球","detail":"花费 20 金币","args":[9,7,20],"confirm":true}
	panel.refresh([status,home,buy])
	if not check(menu.business_button.is_visible_in_tree() and not menu.surface_tools.visible,"太空缺少独立业务入口"):return
	menu.business_button.pressed.emit()
	panel.search.text="购星"
	panel.search.text_changed.emit(panel.search.text)
	if not check(panel.groups==["星球"] and panel.selected==buy,"跨分类搜索未定位到购买项"):return
	panel.execute.pressed.emit()
	panel.search.text="不存在"
	panel.search.text_changed.emit(panel.search.text)
	if not check(panel.choices.item_count==0 and not panel.confirm.visible,"过滤后残留可提交操作"):return
	panel.search.clear()
	panel.search.text_changed.emit("")
	panel.execute.pressed.emit()
	if not check(sent.is_empty() and panel.detail.text=="太空" and panel.execute.disabled,"状态行不应提交"):return
	panel.choices.select(1)
	panel.choices.item_selected.emit(1)
	panel.execute.pressed.emit()
	if not check(sent==["D 1 22 3"],"普通操作参数或命令不符"):return
	panel.tabs.current_tab=1
	panel.execute.pressed.emit()
	panel.refresh([buy,home,status])
	if not check(panel.confirm.visible and panel.tabs.current_tab==0 and sent.size()==1,"目录重排应保留选择和确认"):return
	var changed:=buy.duplicate()
	changed.detail="花费 20 金币，另收手续费"
	panel.refresh([changed,home,status])
	panel.confirm.pressed.emit()
	if not check(not panel.confirm.visible and sent.size()==1,"详情变化后不得确认原操作"):return
	panel.execute.pressed.emit()
	panel.cancel.pressed.emit()
	if not check(not panel.confirm.visible and sent.size()==1,"取消不应提交"):return
	panel.execute.pressed.emit()
	panel.confirm.pressed.emit()
	panel.set_transaction(true,"等待服务端确认")
	panel.execute.pressed.emit()
	panel.confirm.pressed.emit()
	if not check(panel.execute.disabled and sent==["D 1 22 3","D 9 7 20"],"未确认时不应重复提交"):return
	panel.set_transaction(false,AssetRequests.result_text(7))
	panel.execute.pressed.emit()
	panel.refresh([home])
	panel.confirm.pressed.emit()
	if not check(sent.size()==2 and panel.execute.disabled and panel.feedback.text.contains("拒绝"),"过期操作或拒绝提示异常"):return
	menu.refresh_destinations({"scene_kind":3,"routes":[],"destinations":[]})
	if not check(not menu.business_center.visible and panel.rows.is_empty(),"换场后应关闭业务并清空目录"):return
	if not check(check_reconnect(),"非地表请求、异地重连或序号校验失败"):return
	print("Godot world operations OK")
	quit(0)

func check_reconnect()->bool:
	var assets:=AssetRequests.new()
	var path:="user://world-operations-test-%d"%Time.get_ticks_usec()
	var frame:={"world_id":12,"universe_id":2,"instance_id":3,"epoch":4,"scene_kind":1,"asset_seq":5}
	var published:Array=[]
	assets.request_ready.connect(func(scope,serial,kind,args):published.append([scope,serial,kind,args]))
	assets.commands=PackedStringArray(["D","C"])
	assets.restore(path,frame)
	if assets.submit("C","3",frame).is_empty():return false
	if not assets.submit("D","1 22 3",frame).is_empty():return false
	if assets.submit("D","1 22 3",frame).is_empty() or assets.begin_travel(9).is_empty():return false
	assets.reset()
	assets.commands=PackedStringArray(["D","C"])
	frame.merge({"instance_id":99,"epoch":1,"asset_seq":6},true)
	assets.restore(path,frame)
	if published.size()!=2 or published[1]!=[{"universe_id":2,"instance_id":3,"epoch":1},6,"D","1 22 3"]:return false
	assets.pending_command=8
	var reply:={"asset_reply_serial":6,"asset_reply_command":7,"asset_reply_result":16}
	assets.acknowledge(reply)
	if assets.pending!=6 or not FileAccess.file_exists(assets.path):return false
	reply.asset_reply_command=8
	assets.acknowledge(reply)
	return assets.pending==0 and assets.notice.contains("重新选择") and not FileAccess.file_exists(assets.path)
