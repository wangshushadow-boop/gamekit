extends SceneTree

class TestClient extends "res://lan/client.gd":
	var commands:Array[String]=[]
	func send_asset(kind:String,args:String)->void:
		commands.append(kind+" "+args)

func _initialize()->void:
	run.call_deferred()

func check(ok:bool,message:String)->bool:
	if not ok:
		push_error(message)
		quit(1)
	return ok

func run()->void:
	var client:=TestClient.new()
	root.add_child(client)
	client.set_process(false)
	client.facilities.refresh_build_catalog([{"kind":42,"name":"仓库"},{"kind":7,"name":"小屋"}])
	client.facilities.building.select(1)
	client.facilities.refresh_build_catalog([{"kind":7,"name":"新小屋"},{"kind":42,"name":"仓库"}])
	client.facilities.craft_button.pressed.emit()
	client.facilities.place_button.pressed.emit()
	if not check(client.commands==["C 7","B 7 0"],"目录重排后制作和放置应使用所选 kind"):return
	client.facilities.refresh_build_catalog([])
	if not check(client.facilities.craft_button.disabled and client.facilities.place_button.disabled,"空目录应禁用操作"):return
	# 经过 JSON 解码，覆盖服务端数值与 Godot 控件索引间的转换。
	var row:Dictionary=JSON.parse_string('{"id":5,"name":"仓库","owner":1,"scope":0,"capability":1,"revision":1,"actions":{"withdraw":1,"remove":0,"upgrade":0,"scopes":[]},"items":[[8,"wood","木材",3],[9,"stone","石料",4]]}')
	client.facilities.show_facilities([row],0)
	client.facilities.stored_choice.select(1)
	row.items[1][3]=2
	client.facilities.show_facilities([row],0)
	if not check(client.facilities.stored_choice.selected==1 and client.facilities.stored_choice.get_item_text(1)=="石料 ×2","同一物品实例部分取出后应保留选择并刷新数量"):return
	if not check(client.facilities.facility_buttons[8].disabled and client.facilities.facility_buttons[9].disabled and client.facilities.facility_buttons[12].disabled,"占用设施应显示服务端禁用状态"):return
	row.actions=JSON.parse_string('{"remove":1,"upgrade":1,"scopes":[1]}')
	client.facilities.show_facilities([row],0)
	if not check(not client.facilities.facility_buttons[8].disabled and not client.facilities.facility_buttons[9].disabled and not client.facilities.facility_buttons[12].disabled and client.facilities.access_scope.selected==1,"可变更的权限范围应使用服务端结果"):return
	var view=client.view
	# 新编号沿用仓库预设，放置预览和地表实体共用此模型入口。
	view.art.building_visuals["42"]="warehouse"
	var warehouse:Node3D=view.building_model(42,1)
	var has_model:=warehouse.get_child_count()>0
	warehouse.free()
	if not check(has_model,"新建筑编号应能复用仓库外观"):return
	view.actors.append(Node3D.new())
	view.actors.append(Node3D.new())
	for actor in view.actors:view.add_child(actor)
	var targets:Dictionary={"actors":[{"attackable":false},{"attackable":false}]}
	view.target_rows.read(targets)
	if not check(not view.can_lock(1),"友方离线后仍不可锁定"):return
	targets.actors[1].attackable=true
	if not check(view.can_lock(1),"可攻击目标应能锁定"):return
	print("Godot LAN projection OK")
	quit(0)
