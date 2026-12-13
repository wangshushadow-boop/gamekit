extends SceneTree

const ClientMenu=preload("res://ui/client_menu.gd")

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
	var chart:=menu.star_map
	var choices:=menu.destinations
	var sent:Array[String]=[]
	menu.travel_requested.connect(func(target):sent.append(target))
	var frame:={"scene_kind":0,"planet_id":12,"instance_id":42,"epoch":1,
		"destinations":[
			{"id":12,"style":1,"planet_type_id":7,"home":true,"owner_id":9,"public_access":false,"x":1,"y":5,"z":2},
			{"id":99,"style":2,"planet_type_id":8,"home":false,"owner_id":0,"public_access":true,"x":30,"y":-7,"z":-21}],
		"routes":[
			{"scene_kind":0,"instance_id":41,"planet_id":99,"city":false},
			{"scene_kind":0,"instance_id":43,"planet_id":99,"city":false},
			{"scene_kind":1,"instance_id":44,"planet_id":0,"city":false},
			{"scene_kind":2,"instance_id":45,"planet_id":0,"city":true},
			{"scene_kind":3,"instance_id":46,"planet_id":0,"city":false}]}
	menu.refresh_destinations(frame)
	menu.show_surface({"planet_id":12,"instance_id":42,"gold":1,"online_count":1,"result":0},0,"")
	menu.business_button.pressed.emit()
	menu.toggle_star_map()
	await process_frame
	if not check(menu.modal_visible() and chart.visible and not menu.business_center.visible,"星图和业务中心应互斥"):return
	if not check(chart.location.text.contains("星球 12") and chart.location.text.contains("42") and chart.detail.text.contains("家园") and chart.travel.disabled,"当前位置或家园标注错误"):return
	var titles:={}
	for i in choices.item_count:titles[choices.get_item_metadata(i)]=choices.get_item_text(i)
	if not check(titles["0 44"].begins_with("太空") and titles["0 45"].contains("主城") and titles["0 46"].begins_with("副本"),"星系入口标签错误"):return
	var event:=InputEventMouseButton.new()
	event.pressed=true
	event.button_index=MOUSE_BUTTON_LEFT
	event.position=chart.point(frame.destinations[1])
	chart.plot.gui_input.emit(event)
	if not check(chart.detail.text.contains("海洋") and chart.detail.text.contains("-7") and chart.detail.text.contains("无主"),"星图点击未选中坐标对应星球"):return
	chart.travel.pressed.emit()
	chart.travel.pressed.emit()
	if not check(sent==["99 0"],"星球旅行重复提交"):return
	menu.set_transaction(false,"")
	menu.show_surface({"planet_id":12,"instance_id":42,"gold":1,"online_count":1,"result":8},0,"")
	menu.set_transaction(false,"")
	if not check(chart.feedback.text.contains("无法前往") and not chart.travel.disabled,"拒绝原因或重试入口丢失"):return
	chart.search.text="分线"
	chart.search.text_changed.emit("分线")
	if not check(choices.item_count==2 and chart.travel.disabled,"过滤后不应操作已隐藏的目标"):return
	choices.select(1)
	choices.item_selected.emit(1)
	frame.routes.reverse()
	menu.refresh_destinations(frame)
	chart.travel.pressed.emit()
	if not check(chart.visible and sent==["99 0","0 43"],"目录重排丢失分线选择"):return
	menu.set_transaction(false,"")
	frame.routes.remove_at(3)
	menu.refresh_destinations(frame)
	chart.travel.pressed.emit()
	if not check(chart.travel.disabled and sent.size()==2,"失效入口不得提交"):return
	frame.instance_id=45
	frame.scene_kind=2
	frame.planet_id=0
	menu.refresh_destinations(frame)
	if not check(not menu.modal_visible() and chart.location.text.contains("主城"),"换场应关闭星图并更新位置"):return
	menu.toggle_star_map()
	menu.toggle_menu()
	if not check(not menu.modal_visible() and not menu.hud.visible,"退出星图应返回游戏"):return
	print("Godot star map OK")
	quit(0)
