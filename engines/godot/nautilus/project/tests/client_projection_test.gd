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

func check_client_rules(client)->bool:
	var files:Dictionary={}
	for key in ["input_behavior.yaml","movement_visual.yaml","render_performance.yaml","combat_feedback.yaml"]:
		files[key]=FileAccess.get_file_as_string("res://"+key)
	files["input_defaults.yaml"]=FileAccess.get_file_as_string("res://input/defaults.yaml")
	files["config/presentation.yaml"]=FileAccess.get_file_as_string(preload("res://data_paths.gd").data_root().path_join("config/presentation.yaml"))
	var behavior:Dictionary=client.bindings.parse(files["input_behavior.yaml"])
	var movement:Dictionary=client.bindings.parse(files["movement_visual.yaml"])
	var render:Dictionary=client.bindings.parse(files["render_performance.yaml"])
	var feedback:Dictionary=client.bindings.parse(files["combat_feedback.yaml"])
	var bindings:Dictionary=client.bindings.parse(files["input_defaults.yaml"])
	var presentation:Dictionary=client.bindings.parse(files["config/presentation.yaml"])
	behavior.lock_range_m=23
	movement.jump_prepare_idle_weight=0.65
	render.pool_limit=33
	feedback.debug_radius_m=18
	feedback.debug_enabled=true
	bindings.walk_forward.label="向前"
	# 服务器改变默认键位时，不覆盖玩家自定义的动作。
	client.bindings.current.jump=["KeyJ"]
	bindings.jump.keys=["KeyY"]
	presentation.assets.bindings.player.height_m=2.1
	var changes:Dictionary={"input_behavior.yaml":behavior,"movement_visual.yaml":movement,
		"render_performance.yaml":render,"combat_feedback.yaml":feedback,
		"input_defaults.yaml":bindings,"config/presentation.yaml":presentation}
	for key in changes:files[key]=JSON.stringify(changes[key])
	if not client.client_rules.apply(client,files):return false
	var view=client.view
	if view.lock_range_m!=23 or view.movement_visual.jump_prepare_idle_weight!=0.65:return false
	if view.arrow_pool.limit!=33 or view.feedback.config.debug_radius_m!=18 or view.combat_debug.enabled:return false
	if client.bindings.labels.walk_forward!="向前" or view.art.entries.player.height!=2.1:return false
	if client.bindings.defaults.jump!=["KeyY"] or client.bindings.current.jump!=["KeyJ"]:return false
	behavior.lock_range_m=30
	if not client.client_rules.apply(client,{"input_behavior.yaml":JSON.stringify(behavior)}):return false
	if view.lock_range_m!=30 or view.arrow_pool.limit!=33:return false
	behavior.lock_range_m=-1
	return not client.client_rules.apply(client,{"input_behavior.yaml":JSON.stringify(behavior)}) and view.lock_range_m==30

func check_cartesian_rules(client)->bool:
	# 迟加入太空时尚无地表地图，表现改动仍要保留到返回地表。
	var behavior:Dictionary=client.bindings.parse(FileAccess.get_file_as_string("res://input_behavior.yaml"))
	behavior.lock_range_m=26
	var render:Dictionary=client.view.render_config.duplicate()
	render.pool_limit=37
	var packet:={"epoch":1,"world_id":1,"instance_id":2,"scene_kind":1,"routes":[],"destinations":[],
		"asset_commands":[],"world_asset_actions":[],"online_count":1,"result":0,"residents":[[42,[1.,2.,3.],[0.,0.,-1.]]],
		"tick":30,"ack":0,"reliable_ack":0,"self":42,"player_id":11,"universe_id":1,
		"cartesian_speed_mps":5.,"cartesian_movement":[0.,0.,0.],
		"rules_revision":7,"live_rules":{"render_performance.yaml":JSON.stringify(render).to_utf8_buffer().hex_encode()}}
	client.deadline=1
	client.profile_path="user://nautilus-cartesian-test"
	client.receive(packet)
	if not client.local_space or client.view.arrow_pool.limit!=37 or not client.client_rules.rebuild:return false
	packet=packet.duplicate(true)
	packet.tick=32
	packet.rules_revision=8
	packet.live_rules={"input_behavior.yaml":JSON.stringify(behavior).to_utf8_buffer().hex_encode()}
	client.receive(packet)
	packet=packet.duplicate(true)
	packet.tick=34
	packet.erase("live_rules")
	client.receive(packet)
	if client.view.lock_range_m!=26 or not client.client_rules.rebuild or client.frame.rules.revision!=8:return false
	client.stop("测试退出")
	return client.local_space==null and client.latest.is_empty() and client.frame.rules.revision>0

func check_diagnostics(client)->bool:
	var key:=InputEventKey.new()
	key.pressed=true
	client.latest={"player_id":11,"self":42,"scene_kind":1,"instance_id":9,"online_count":2,
		"epoch":3,"tick":100,"rules_revision":7,"ack":6,"reliable_ack":5}
	for code in [KEY_F7,KEY_F9]:
		key.physical_keycode=code
		client._input(key)
	if client.performance_panel or client.view.combat_debug.enabled:return false
	client.discovery.development=true
	for code in [KEY_F7,KEY_F9]:
		key.physical_keycode=code
		client._input(key)
	key.echo=true
	client._input(key)
	if not client.performance_panel.visible or not client.view.combat_debug.enabled:return false
	client.performance_panel.sample(client,0.3)
	client.update_debug_info()
	var text:String=client.performance_panel.label.text
	if not text.contains("FPS") or not text.contains("KiB/s"):return false
	if not client.view.combat_debug.session.text.contains("玩家 11"):return false
	client.latest.merge({"scene_kind":0,"planet_id":7,"gold":39},true)
	client.frame.state.world_origin=Vector3.UP
	client.frame.state.actors=[{"hp":10,"max_hp":15}]
	client.peer.rx_bytes=1024
	client.performance_panel.sample(client,0.5)
	client.update_debug_info()
	if not client.performance_panel.label.text.contains("收 2.0"):return false
	if not client.view.combat_debug.session.text.contains("星球 7"):return false
	client.latest.scene_kind=1
	client.update_debug_info()
	if client.view.combat_debug.label.visible or client.view.combat_debug.session.text.contains("星球 7"):return false
	key.echo=false
	client._input(key)
	if client.view.combat_debug.enabled:return false
	client._input(key)
	client.stop("测试退出")
	client.discovery.development=false
	return not client.performance_panel.visible and not client.view.combat_debug.enabled

func check_menu(client)->bool:
	var menu=client.menu
	var guild=menu.organization
	menu.show_surface({"planet_id":1,"instance_id":1,"gold":0,"online_count":2,"result":0,
		"organization":{"id":0,"rights":0,"invite":73}},0,"")
	menu.guild_button.pressed.emit()
	if not guild.is_visible_in_tree() or menu.operations.is_visible_in_tree():return false
	menu.set_transaction(true,"等待确认")
	guild.accept.pressed.emit()
	if not client.commands.is_empty() or not guild.accept.disabled:return false
	menu.set_transaction(false,"")
	guild.accept.pressed.emit()
	guild.refresh({"id":73,"rights":127,"invite":0,"leader":false})
	if guild.management.visible:return false
	guild.leave.pressed.emit()
	guild.cancel.pressed.emit()
	guild.confirm.pressed.emit()
	guild.refresh({"id":5,"rights":127,"leader":true,"invite":0,"candidates":[42],"members":[[40,1],[41,1]]})
	guild.members.select(1)
	guild.members.item_selected.emit(1)
	guild.permissions[0].button_pressed=false
	guild.save.pressed.emit()
	if not guild.save.disabled:return false
	guild.permissions[1].button_pressed=true
	guild.save.pressed.emit()
	guild.remove.pressed.emit()
	guild.refresh({"id":5,"rights":127,"leader":true,"invite":0,"candidates":[],"members":[[40,1]]})
	guild.confirm.pressed.emit()
	if client.commands!=["O 3 73 0","O 5 41 2"]:return false
	menu.close_menu()
	client.commands.clear()
	menu.add_business_panel(Control.new())
	menu.toggle_menu()
	menu.business_button.pressed.emit()
	if menu.hud.visible or not menu.business_center.visible:return false
	menu.toggle_menu()
	if menu.business_center.visible:return false
	menu.business_button.pressed.emit()
	menu.refresh_destinations({"scene_kind":1,"routes":[],"destinations":[]})
	return not menu.business_center.visible and not menu.surface_tools.visible and not menu.guild_button.visible

func run()->void:
	var client:=TestClient.new()
	root.add_child(client)
	client.set_process(false)
	if not check(check_cartesian_rules(client),"非地表首次收包、增量和退出失败"):return
	if not check(check_client_rules(client),"客户端首次和增量配置应用失败"):return
	if not check(check_diagnostics(client),"开发快捷键、只读诊断与登出清理失败"):return
	if not check(check_menu(client),"组织邀请、权限目标或业务中心切换失败"):return
	client.menu.facilities.refresh_build_catalog([{"kind":42,"name":"仓库"},{"kind":7,"name":"小屋"}])
	client.menu.facilities.building.select(1)
	client.menu.facilities.refresh_build_catalog([{"kind":7,"name":"新小屋"},{"kind":42,"name":"仓库"}])
	client.menu.facilities.craft_button.pressed.emit()
	client.menu.facilities.place_button.pressed.emit()
	if not check(client.commands==["C 7","B 7 0"],"目录重排后制作和放置应使用所选 kind"):return
	client.menu.facilities.refresh_build_catalog([])
	if not check(client.menu.facilities.craft_button.disabled and client.menu.facilities.place_button.disabled,"空目录应禁用操作"):return
	# 经过 JSON 解码，覆盖服务端数值与 Godot 控件索引间的转换。
	var row:Dictionary=JSON.parse_string('{"id":5,"name":"仓库","owner":1,"scope":0,"capability":1,"revision":1,"actions":{"withdraw":1,"remove":0,"upgrade":0,"scopes":[]},"items":[[8,"wood","木材",3],[9,"stone","石料",4]]}')
	client.menu.facilities.show_facilities([row],0)
	client.menu.facilities.stored_choice.select(1)
	row.items[1][3]=2
	client.menu.facilities.show_facilities([row],0)
	if not check(client.menu.facilities.stored_choice.selected==1 and client.menu.facilities.stored_choice.get_item_text(1)=="石料 ×2","同一物品实例部分取出后应保留选择并刷新数量"):return
	if not check(client.menu.facilities.facility_buttons[8].disabled and client.menu.facilities.facility_buttons[9].disabled and client.menu.facilities.facility_buttons[12].disabled,"占用设施应显示服务端禁用状态"):return
	row.actions=JSON.parse_string('{"remove":1,"upgrade":1,"scopes":[1]}')
	client.menu.facilities.show_facilities([row],0)
	if not check(not client.menu.facilities.facility_buttons[8].disabled and not client.menu.facilities.facility_buttons[9].disabled and not client.menu.facilities.facility_buttons[12].disabled and client.menu.facilities.access_scope.selected==1,"可变更的权限范围应使用服务端结果"):return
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
