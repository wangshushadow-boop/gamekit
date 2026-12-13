extends "res://player_controls.gd"

const CursorStyle=preload("res://ui/cursor.gd")
const Discovery=preload("world_discovery.gd")
var discovery=Discovery.new()
var reticle:=preload("res://ui/bow_reticle.gd").new()
var tools_menu:=Button.new()
var capture:=false
const WorldFrame=preload("frame.gd")
var frame=WorldFrame.new()
var motion_channel=preload("motion_channel.gd").new()
var peer=preload("rtc_session.gd").new()
var latest:Dictionary={}
var sequence:=0
var assets:=preload("asset_requests.gd").new()
var world_asset_actions:=PackedInt32Array()
var next_input:=0
var deadline:=0
var login:=VBoxContainer.new()
var hud:=VBoxContainer.new()
var player_hud:=preload("res://hud.gd").new()
var status:=Label.new()
var bag:=OptionButton.new()
var facilities:=preload("facility_panel.gd").new()
var organization_label:=Label.new()
var organization_target:=LineEdit.new()
var organization_rights:=SpinBox.new()
const SPACE_NAMES:=["地表","太空","室内","副本"]
const CartesianView=preload("cartesian_view.gd")
var local_space:CartesianView
var surface_tools:=VBoxContainer.new()
var destinations:=OptionButton.new()
var planets:Array=[]
var markers:Dictionary={}
var character_name:=LineEdit.new()
var login_key:=""
var profile_path:=""
const PerformancePanel=preload("res://ui/performance_panel.gd")
var performance_panel:PerformancePanel
var next_debug_info:=0

func button(parent:Control,title:String,callback:Callable)->Button:
	var b:=Button.new()
	b.text=title
	b.focus_mode=Control.FOCUS_NONE
	b.pressed.connect(callback)
	parent.add_child(b)
	return b

var window_layout=preload("res://ui/window_layout.gd").new()
var client_rules:=preload("client_rules.gd").new()

func _ready()->void:
	var window:=get_window()
	if DisplayServer.get_name()!="headless":
		var area:=DisplayServer.screen_get_usable_rect(window.current_screen)
		if area.has_area() and window.mode==Window.MODE_WINDOWED:
			var border:=window.get_size_with_decorations()-window.size
			var restored:Vector2i=window_layout.saved_size("game",window.size,window.min_size,area.size-border)
			if window.size!=restored:
				window.size=restored
				window.move_to_center()
		window_layout.track(window,"game")
	assets.request_ready.connect(send_asset_envelope)
	add_child(view)
	add_child(player_hud)
	player_hud.add_child(reticle)
	player_hud.quickbar.inventory=player_hud.bag
	player_hud.quickbar.bind_requested.connect(func(slot,item):send_asset("K","%d %d"%[slot,item]))
	player_hud.quickbar.swap_requested.connect(func(first,second):send_asset("W","%d %d"%[first,second]))
	player_hud.settings_button.hide()
	player_hud.hide()
	player_hud.bag.equip_requested.connect(func(id,slot):send_asset("E","%d %d"%[id,slot]))
	player_hud.bag.unequip_requested.connect(func(slot,index,cell):send_asset("U","%d %d %d"%[slot,index,cell]))
	player_hud.bag.move_requested.connect(func(id,index,cell):send_asset("M","%d %d %d"%[id,index,cell]))
	var layer:=CanvasLayer.new()
	add_child(layer)
	var panel:=PanelContainer.new()
	layer.add_child(panel)
	panel.set_anchors_and_offsets_preset(Control.PRESET_BOTTOM_LEFT)
	panel.grow_vertical=Control.GROW_DIRECTION_BEGIN
	panel.offset_left=16
	panel.offset_top=-16
	panel.offset_bottom=-16
	var box:=VBoxContainer.new()
	panel.add_child(box)
	box.add_child(status)
	box.add_child(login)
	character_name.placeholder_text="角色名"
	character_name.max_length=64
	character_name.text_submitted.connect(func(_name):find_world())
	login.add_child(character_name)
	button(login,"登录并进入世界",find_world)
	button(login,"退出游戏",func():get_tree().quit())
	box.add_child(hud)
	hud.hide()
	tools_menu.text="世界菜单"
	tools_menu.focus_mode=Control.FOCUS_NONE
	tools_menu.toggle_mode=true
	tools_menu.toggled.connect(hud.set_visible)
	box.add_child(tools_menu)
	tools_menu.hide()
	var travel:=HBoxContainer.new()
	hud.add_child(travel)
	travel.add_child(destinations)
	button(travel,"前往",func():
		if destinations.selected>=0:
			send("V","%d %s"%[latest.universe_id,destinations.get_item_metadata(destinations.selected)]))
	hud.add_child(surface_tools)
	button(surface_tools,"背包",toggle_inventory)
	surface_tools.add_child(bag)
	bag.focus_mode=Control.FOCUS_NONE
	var trade:=HBoxContainer.new()
	surface_tools.add_child(trade)
	button(trade,"换主手",switch_item)
	button(trade,"采木",func():pending.append(10))
	button(trade,"采石",func():pending.append(11))
	button(trade,"买种子",func():pending.append(7))
	button(trade,"卖浆果",func():pending.append(6))
	surface_tools.add_child(facilities)
	facilities.craft_requested.connect(func(kind):send_asset("C",str(kind)))
	facilities.place_requested.connect(func(kind,scope):send_asset("B","%d %d"%[kind,scope]))
	facilities.remove_requested.connect(func(id):send_asset("R",str(id)))
	facilities.upgrade_requested.connect(func(id,revision):send_asset("L","%d %d"%[id,revision]))
	facilities.scope_requested.connect(func(id,scope,revision):send_asset("P","%d %d %d"%[id,scope,revision]))
	facilities.grant_requested.connect(func(id,member,rights,revision):send_asset("G","%d %d %d %d"%[id,member,rights,revision]))
	facilities.operation_requested.connect(func(id,op,item,quantity):send_asset("F","%d %d %d %d"%[id,op,item,quantity]))
	bag.item_selected.connect(func(i):facilities.select_bag_item(int(bag.get_item_metadata(i))))
	setup_organization(surface_tools)
	var invite:=Button.new()
	invite.text="复制网页加入码"
	invite.pressed.connect(func():DisplayServer.clipboard_set(discovery.guest_ticket))
	hud.add_child(invite)
	hud.visibility_changed.connect(func():invite.visible=discovery.state==Discovery.HOST and not discovery.development)
	button(hud,"离开世界",func():stop("已离开世界"))
	CursorStyle.install()
	CursorStyle.mark_buttons(panel)
	get_window().focus_exited.connect(release_mouse)
	if not load_gameplay_input():
		login.hide()
		status.text="无法加载操作配置"
		return
	if not frame.start():
		login.hide()
		status.text="无法加载星球数据"
		return
	discovery.found.connect(join_server)
	discovery.failed.connect(stop)
	discovery.notice.connect(func(message:String):status.text=message)
	status.text="输入角色名，首次登录会创建角色"
	character_name.grab_focus()
	if get_tree().has_meta("nautilus_join_name"):
		character_name.text=get_tree().get_meta("nautilus_join_name")
		get_tree().remove_meta("nautilus_join_name")
		find_world.call_deferred()
	elif discovery.development:
		# 先启动世界与管理通道，仍由玩家选择自己的角色。
		login.hide()
		discovery.start()

func load_identity()->bool:
	var name_bytes:=character_name.text.strip_edges().to_utf8_buffer()
	if name_bytes.is_empty() or name_bytes.size()>64:
		status.text="请输入角色名，最多 64 个 UTF-8 字节"
		return false
	# 每个本地角色档案拥有独立随机凭证，不能由角色名推导。
	profile_path="user://identity_"+name_bytes.hex_encode()+".key"
	if FileAccess.file_exists(profile_path):
		login_key=FileAccess.get_file_as_string(profile_path).strip_edges()
	else:
		login_key=Crypto.new().generate_random_bytes(32).hex_encode()
		var file:=FileAccess.open(profile_path,FileAccess.WRITE)
		if file==null:
			status.text="无法保存登录凭证"
			return false
		file.store_string(login_key)
		file.close()
	if login_key.length()!=64 or not login_key.is_valid_hex_number():
		status.text="角色登录凭证无效，请恢复本地身份文件"
		return false
	return true

func find_world()->void:
	if deadline or not load_identity():return
	# 重连从玩家本地默认值开始，避免沿用上个世界的表现和预测规则。
	if frame.rules.revision>0:
		get_tree().set_meta("nautilus_join_name",character_name.text)
		get_tree().reload_current_scene()
		return
	login.hide()
	if discovery.development and discovery.state==Discovery.HOST:
		join_server("127.0.0.1",Discovery.GAME_PORT,discovery.owner_ticket)
		return
	status.text="正在加入本机调试世界…" if discovery.local_guest else "正在寻找局域网世界…"
	discovery.start(not ("--client" in OS.get_cmdline_user_args()))

func join_server(host:String,number:int,ticket:String)->void:
	if ticket.length()!=32 or not ticket.is_valid_hex_number():
		status.text="加入码需要 32 位十六进制字符"
		return
	if login_key.is_empty():
		if discovery.development:
			login.show()
			character_name.grab_focus()
			status.text="本机调试世界已就绪，请输入角色名"
			return
		stop("请输入角色名后登录")
		return
	peer=preload("rtc_session.gd").new()
	if peer.connect_world(host,number,ticket,login_key)!=OK:
		stop("连接服务器失败")
		return
	login.hide()
	status.text="正在连接…"
	deadline=Time.get_ticks_msec()+10000

func clear_space()->void:
	# 只在离开实例时清理反馈；同一实例的地形刷新保留事件进度与受击表现。
	frame.reset_feedback()
	view.feedback.reset()
	view.enemy_hits.reset()
	player_hud.feedback.hide()
	if local_space:
		local_space.queue_free()
		local_space=null
		view.camera.make_current()
	surface_tools.show()

func stop(reason:String)->void:
	if discovery.development:
		print("[开发] ", "连接未建立" if latest.is_empty() else "离开世界")
		if performance_panel:performance_panel.set_enabled(false,peer)
		view.set_combat_debug(false)
	clear_space()
	# 先断开游戏通道，再关闭托管进程。
	peer.close()
	discovery.close()
	latest={}
	for marker in markers.values():marker.queue_free()
	markers.clear()
	release_mouse()
	motion_channel.close()
	deadline=0
	sequence=0
	assets.reset()
	world_asset_actions.clear()
	view.hide()
	player_hud.panel.hide()
	player_hud.hide()
	hud.hide()
	tools_menu.hide()
	tools_menu.set_pressed_no_signal(false)
	next_input=0
	login.show()
	status.text=reason

func send_asset(kind:String,args:String)->void:
	if latest.is_empty():return
	var error:String=assets.submit(kind,args,latest)
	if not error.is_empty():status.text=error

func send_asset_envelope(scope:Dictionary,serial:int,kind:String,args:String)->void:
	sequence+=1
	assets.pending_command=sequence
	if not peer.send(scope,sequence,kind,args,serial,false):
		stop("发送资产事务失败；待确认请求已保存")

func send(kind:String,args:String,continuous:bool=false)->void:
	if latest.is_empty() or (local_space and kind not in ["V","I","X"]):return
	if kind=="V":
		var error:String=assets.begin_travel(sequence+1)
		if not error.is_empty():
			status.text=error
			return
		pending.clear()
	sequence+=1
	if kind=="X":
		if local_space:
			if not local_space.timeline.input(sequence,Vector3.ZERO,frame.clock()):
				stop("局部空间停止输入失败")
				return
		else:frame.cancel_prediction(sequence)
	if kind=="S":frame.predict(sequence,Vector3.ZERO,Vector3.ZERO,frame.timeline.held_flags,0,0,int(args))
	if not peer.send(latest,sequence,kind,args,0,continuous):stop("发送失败，请重连")

func send_motion(move:Vector3,face:Vector3,flags:int,action:int)->void:
	if action in world_asset_actions:
		send_asset("J",str(action))
		return
	var target:int=view.lock_id if action in [3,20,22,29,30,32] and view.lock_target>=0 else 0
	# 举盾、瞄准等持续动作的边沿也走可靠通道，普通移动走无序实时通道。
	var edge:bool=((flags^frame.timeline.held_flags)&(1|2|4|8|16|32))!=0
	send("I","%.7f %.7f %.7f %.7f %.7f %.7f %d %d %d"%[move.x,move.y,move.z,face.x,face.y,face.z,flags,action,target],action==0 and not edge)
	if not latest.is_empty():frame.predict(sequence,move,face,flags,action,target)

func flush_controls()->void:
	if view.distance<60 and (primary_binding.get("info",{}).get("projectile",false) or secondary_binding.get("info",{}).get("projectile",false)):
		var ray:=aim_ray()
		send("A","%.7f %.7f %.7f %.7f %.7f %.7f"%[ray[0].x,ray[0].y,ray[0].z,ray[1].x,ray[1].y,ray[1].z],pending.is_empty())
		if not latest.is_empty():frame.timeline.aim(sequence,ray[0],ray[1],frame.clock())
	var movement:=movement_direction()
	var flags:=motion_flags(movement)
	var facing:=facing_direction(movement,flags)
	for action in pending:
		send_motion(evade_direction if action in [18,21] else movement,facing,flags,action)
	pending.clear()
	send_motion(movement,facing,flags,0)

func switch_item()->void:
	if bag.selected>=0 and int(latest.items[bag.selected][5])==0:
		send("S",str(int(latest.items[bag.selected][0])))

func setup_organization(parent:Control)->void:
	var panel:=VBoxContainer.new()
	parent.add_child(panel)
	panel.add_child(organization_label)
	var row:=HBoxContainer.new()
	panel.add_child(row)
	organization_target.placeholder_text="玩家ID/组织ID"
	row.add_child(organization_target)
	organization_rights.min_value=0
	organization_rights.max_value=127
	organization_rights.value=27
	organization_rights.tooltip_text="查看1 存入2 取出4 使用8 领取16 拆除32 管理64"
	row.add_child(organization_rights)
	for entry in [[1,"创建组织"],[2,"邀请"],[3,"接受"],[4,"离开"],[5,"成员权限"]]:
		var action:int=entry[0]
		button(row,entry[1],func():
			var target:int=organization_target.text.to_int()
			if action==3:target=int(latest.get("organization",{}).get("invite",target))
			send_asset("O","%d %d %d"%[action,target,int(organization_rights.value)]))

func release_mouse()->void:
	if capture:
		capture=false
		Input.mouse_mode=Input.MOUSE_MODE_VISIBLE
	bindings.clear()
	gestures.reset()
	pending.clear()
	view.set_bow_aim(false)
	send("X","")

func _exit_tree()->void:
	latest={}
	if peer:peer.close()
	window_layout.save()
	discovery.close()
	release_mouse()
	CursorStyle.uninstall()

func toggle_inventory()->void:
	if latest.is_empty():return
	release_mouse()
	tools_menu.button_pressed=false
	player_hud.show_tab(0)
	if player_hud.panel.visible:player_hud.bag.draw_inventory(frame.inventory(latest))

func update_debug_info()->void:
	var kind:=int(latest.scene_kind)
	var debug=view.combat_debug
	debug.label.visible=kind==0
	debug.session.text="联机调试 · F9\n玩家 %d  |  实体 %d  |  同场 %d 人\n%s · 实例 %d  |  代次 %d\n模拟步 %d  |  配置版本 %d\n移动确认 %d  |  可靠确认 %d"%[
		latest.player_id,latest["self"],latest.online_count,SPACE_NAMES[kind],latest.instance_id,latest.epoch,
		latest.tick,latest.rules_revision,latest.ack,latest.reliable_ack]
	if kind==0:
		var actor:Dictionary=frame.state.actors[0]
		debug.session.text+="\n星球 %d  |  生命 %.1f / %.1f  |  金币 %d\n位置 %s m"%[
			latest.planet_id,actor.hp,actor.max_hp,latest.gold,frame.state.world_origin.snappedf(.01)]
	elif local_space:
		var position:Vector3=local_space.targets.get(int(latest["self"]),Vector3.ZERO)
		debug.session.text+="\n位置 %s m"%position.snappedf(.01)
	next_debug_info=Time.get_ticks_msec()+250

func _input(event:InputEvent)->void:
	if discovery.development and not latest.is_empty() and event is InputEventKey and event.physical_keycode in [KEY_F7,KEY_F9]:
		if event.pressed and not event.echo:
			if event.physical_keycode==KEY_F7:
				if not performance_panel:
					performance_panel=PerformancePanel.new()
					view.combat_debug.layer.add_child(performance_panel)
				performance_panel.set_enabled(not performance_panel.visible,peer)
			else:
				view.set_combat_debug(not view.combat_debug.enabled)
				if view.combat_debug.enabled:update_debug_info()
		get_viewport().set_input_as_handled()
		return
	if local_space:
		if event.is_action_pressed("ui_cancel"):tools_menu.button_pressed=not hud.visible
		return
	if latest.is_empty():return
	var key:String=bindings.token(event)
	if (event is InputEventKey or (capture and event is InputEventMouseButton)) and bindings.action_for(key)=="inventory" and event.is_pressed():
		if not event.is_echo():toggle_inventory()
	elif bindings.held.has(key) and not event.is_pressed():
		if release_gameplay_key(key,true):send("X","")
		next_input=0
	elif event is InputEventKey and event.physical_keycode==KEY_ESCAPE and event.pressed:
		if not event.is_echo():
			release_mouse()
			if player_hud.panel.visible:player_hud.panel.hide()
			else:tools_menu.button_pressed=not hud.visible
	elif player_hud.panel.visible and not event is InputEventKey:return
	elif capture and view.handle_camera_input(event,true):
		get_viewport().set_input_as_handled()
		return
	elif (event is InputEventKey or (capture and event is InputEventMouseButton)) and event.is_pressed():
		var action:String=bindings.action_for(key)
		if action.begins_with("quickslot_"):
			if not event.is_echo() and not player_hud.panel.visible and view.distance<60:
				pending.append(24+int(action.trim_prefix("quickslot_"))-1)
			get_viewport().set_input_as_handled()
			return
		if player_hud.panel.visible and action in ["primary_action","secondary_action"]:return
		if not press_gameplay(action,key,event.is_echo(),not player_hud.panel.visible):return
		next_input=0
	else:return
	get_viewport().set_input_as_handled()

func _unhandled_input(event:InputEvent)->void:
	if latest.is_empty() or local_space or not event.is_pressed():return
	if event is InputEventMouseButton and bindings.action_for(bindings.token(event))=="inventory":
		toggle_inventory()
		get_viewport().set_input_as_handled()
		return
	if player_hud.panel.visible:return
	if event is InputEventMouseButton and event.button_index==MOUSE_BUTTON_LEFT and view.distance>=60:
		var star:int=view.pick_star(event.position)
		if star:
			send("V","%d %d 0"%[latest.universe_id,star])
			get_viewport().set_input_as_handled()
			return
	if view.handle_camera_input(event,capture):return
	if event is InputEventMouseButton and event.button_index in [MOUSE_BUTTON_LEFT,MOUSE_BUTTON_RIGHT,MOUSE_BUTTON_MIDDLE]:
		tools_menu.button_pressed=false
		capture=true
		Input.mouse_mode=Input.MOUSE_MODE_CAPTURED
		var key:String=bindings.token(event)
		press_gameplay(bindings.action_for(key),key,false,true)
		next_input=0
		get_viewport().set_input_as_handled()

func receive(packet:Dictionary)->void:
	var delivery:=WorldFrame.delivery(packet,latest)
	if delivery==WorldFrame.Delivery.STALE:return
	if delivery==WorldFrame.Delivery.INVALID:
		stop("场景或确认序号与当前连接不一致")
		return
	var first:bool=latest.is_empty()
	var baseline:=delivery==WorldFrame.Delivery.BASELINE
	if baseline:
		if not packet.has_all(["routes","destinations","scene_kind"]) or (int(packet.scene_kind)==0 and not packet.has("map")):
			stop("缺少星图或场景基线")
			return
		latest={}
		clear_space()
		player_hud.panel.hide()
		release_mouse()
		motion_channel.clear_tracks()
		next_input=0
		frame.terrain.clear()
		for marker in markers.values():marker.queue_free()
		markers.clear()
		planets.clear()
		destinations.clear()
		for row in packet.destinations:
			planets.append({"id":int(row.id),"style":int(row.style),"planet_type_id":int(row.planet_type_id),"position":Vector3(row.x,row.y,row.z)})
			destinations.add_item("星球 %d"%int(row.id))
			destinations.set_item_metadata(destinations.item_count-1,"%d 0"%int(row.id))
			if int(row.id)==int(packet.planet_id):destinations.select(destinations.item_count-1)
		for row in packet.routes:
			var title:String=SPACE_NAMES[int(row.scene_kind)]
			if int(row.scene_kind)==0:title="星球 %d 分线"%int(row.planet_id)
			destinations.add_item("%s · %d"%[title,int(row.instance_id)])
			destinations.set_item_metadata(destinations.item_count-1,"0 %d"%int(row.instance_id))
			if int(row.instance_id)==int(packet.instance_id):destinations.select(destinations.item_count-1)
		if int(packet.scene_kind)!=0:
			view.hide()
			player_hud.hide()
			surface_tools.hide()
			tools_menu.show()
			local_space=CartesianView.new()
			add_child(local_space)
			local_space.build(int(packet.scene_kind))
		if not packet.get("asset_commands") is Array or not packet.get("world_asset_actions") is Array:
			stop("缺少服务端资产命令目录")
			return
		assets.commands=PackedStringArray(packet.asset_commands)
		world_asset_actions=PackedInt32Array(packet.world_asset_actions)
	# 账本属于整个会话。所有空间先恢复和消费回执，再进入各自的画面更新。
	if first:
		assets.restore(profile_path,packet)
		if not deadline:return
	assets.acknowledge(packet)
	var previous:Array=frame.state.actors
	var previous_collision:=int(frame.state.get("collision_revision",-1))
	if not frame.apply(packet):
		stop("场景配置不同，请使用同一版本")
		return
	if not local_space:motion_channel.merge(packet)
	if not client_rules.apply(self,frame.rules.changed):
		stop("本机无法加载服务端配置："+client_rules.error)
		return
	if discovery.development:
		if baseline:
			print("[开发] %s · 玩家 %d · 实例 %d"%["登录" if first else "旅行",packet.player_id,packet.instance_id])
			next_debug_info=0
		if not frame.rules.changed.is_empty():print("[开发] 已应用配置版本 ",int(packet.rules_revision))
	if local_space:
		if not local_space.sync(packet,frame.clock()):
			stop("局部空间快照与本机模拟不一致")
			return
		latest=packet
		status.text="%s %d · %d 人 · WASD 移动"%[SPACE_NAMES[int(packet.scene_kind)],int(packet.instance_id),int(packet.online_count)]
		if int(packet.scene_kind)==1:status.text+=" · 空格上升 Ctrl 下降"
		if int(packet.result)!=0:status.text+=" · 操作未完成"
		if not assets.notice.is_empty():status.text+="\n"+assets.notice
		deadline=Time.get_ticks_msec()+10000
		return
	if packet.has("map"):
		for building in packet.map.build_catalog:
			if not view.art.building_visuals.has(str(int(building.kind))):
				stop("缺少建筑 %d 的外观，请核对客户端表现配置"%int(building.kind))
				return
		facilities.refresh_build_catalog(packet.map.build_catalog)
	var state:Dictionary=frame.state
	# 同一分线内改地也会刷新地形；保持相机，避免画面仍沿用旧地表。
	if baseline or client_rules.rebuild or int(state.collision_revision)!=previous_collision:
		view.show()
		player_hud.show()
		if player_hud.figures.is_empty() or client_rules.rebuild:player_hud.setup_preview(view.art)
		view.rebuild(state,frame.terrain,frame.scenery,planets,not baseline)
		client_rules.rebuild=false
	elif not packet.entered.is_empty() or not packet.left.is_empty():
		view.sync_roster(previous,state.actors)
	if player_hud.panel.visible and (latest.is_empty() or latest.items!=packet.items or latest.bag_names!=packet.bag_names):
		player_hud.bag.draw_inventory(frame.inventory(packet))
	player_hud.draw_personal_state(state)
	player_hud.quickbar.visible=view.distance<60
	if player_hud.quickbar.visible:
		player_hud.quickbar.render(state.quickbar,int(state.secondary_binding.kind)==2,bindings.current,player_hud.panel.visible)
	if latest.is_empty() or latest.items!=packet.items:
		var selected:int=bag.get_item_metadata(bag.selected) if bag.selected>=0 else 0
		bag.clear()
		for row in packet.items:
			bag.add_item("%s ×%d%s"%[row[2],row[3]," · 已装备" if row[4]>=0 else ""])
			bag.set_item_metadata(bag.item_count-1,int(row[0]))
			if int(row[0])==selected:bag.select(bag.item_count-1)
	if baseline and int(packet.epoch)==1:
		print("Nautilus LAN connected (seat %d)" % int(packet.seat))

	view.friendly_players=PackedInt64Array(packet.players)
	for id in markers.keys():
		if id not in view.friendly_players:
			markers[id].queue_free()
			markers.erase(id)
	for id in view.friendly_players:
		if id==int(packet["self"]) or markers.has(id):continue
		var marker:=Label3D.new()
		marker.billboard=BaseMaterial3D.BILLBOARD_ENABLED
		marker.modulate=Color.AQUAMARINE
		marker.text="队友"
		view.add_child(marker)
		markers[id]=marker
	update_hand_bindings(state,true)
	latest=packet
	var selected_item:=int(bag.get_item_metadata(bag.selected)) if bag.selected>=0 else 0
	facilities.show_facilities(packet.get("facilities",[]),selected_item)
	var org:Dictionary=packet.get("organization",{})
	organization_label.text="组织 %d · 权限 %d · 邀请 %d"%[int(org.get("id",0)),int(org.get("rights",0)),int(org.get("invite",0))]
	tools_menu.show()
	var result:String={0:"",8:"无法前往所选目的地",24:"已制作",25:"材料不足",26:"位置受阻",27:"已建造",28:"已拆除",31:"无建筑操作权限",16:"状态已变化，请刷新"}.get(int(packet.result),"操作未完成")
	status.text="星球 %d · 实例 %d · 玩家 %d · 金币 %d · 本实例 %d 人"%[int(packet.planet_id),int(packet.instance_id),int(packet.get("player_id",0)),int(packet.gold),int(packet.online_count)]
	if not markers.is_empty():status.text+=" · %d 位队友在附近"%markers.size()
	if not result.is_empty():status.text+="\n"+result
	if not assets.notice.is_empty():status.text+="\n"+assets.notice
	deadline=Time.get_ticks_msec()+10000

func _process(dt:float)->void:
	discovery.poll(not latest.is_empty())
	if not deadline:return
	var now:=Time.get_ticks_msec()
	if now>deadline or not peer.poll():
		stop("与世界的连接已断开，可重新寻找")
		return
	if not peer.opened:return
	for channel in [peer.control,peer.motion]:
		while deadline and channel.get_available_packet_count():
			var packet:Dictionary=peer.receive(channel)
			if packet.is_empty():continue
			if packet.has("error"):
				stop("协议不匹配")
				return
			if packet.has("motion"):
				if not local_space:motion_channel.sample(packet,frame,latest)
			else:receive(packet)
	if latest.is_empty():return
	if performance_panel and performance_panel.visible:performance_panel.sample(self,dt)
	if view.combat_debug.enabled and now>=next_debug_info:update_debug_info()
	if local_space:
		if now>=next_input:
			var y:=0
			if int(latest.scene_kind)==1:y=int(Input.is_key_pressed(KEY_SPACE))-int(Input.is_key_pressed(KEY_CTRL))
			var direction:=Vector3(int(Input.is_physical_key_pressed(KEY_D))-int(Input.is_physical_key_pressed(KEY_A)),y,int(Input.is_physical_key_pressed(KEY_S))-int(Input.is_physical_key_pressed(KEY_W))).normalized()
			var axes:="%.9f %.9f %.9f"%[direction.x,direction.y,direction.z]
			send("I",axes+" "+axes+" 0 0 0",true)
			if not local_space:return
			if not local_space.timeline.input(sequence,direction,frame.clock()):
				stop("局部空间移动输入失败")
				return
			next_input=now+40
		if not local_space.follow(int(latest.self),dt,frame.clock()):
			stop("局部空间预测失败")
		return
	if now>=next_input or not pending.is_empty():
		flush_controls()
		# 保留 20 ms 节拍；60 Hz 渲染下不会每次向后取整成 33 ms。
		if next_input==0 or next_input>now:next_input=now
		next_input=now+20-(now-next_input)%20
	var render_time:float=frame.clock()
	frame.interpolate(dt,render_time)
	if frame.timeline.failed:
		stop("本机角色模拟失败，请重新加入世界")
		return
	motion_channel.interpolate(frame,dt)
	var rendered:Dictionary=frame.actions.draw(frame,render_time,motion_channel.tracks)
	var batch:Dictionary=frame.take_feedback()
	view.draw_state(rendered,dt,batch.impacts)
	var message:=WorldView.CombatFeedback.notice(batch,int(rendered.actors[0].id))
	if not message.is_empty():player_hud.notice(message)
	update_reticle(reticle,rendered.attack)
	for i in range(view.actors.size()-markers.size(),view.actors.size()):
		var row:Dictionary=frame.state.actors[i]
		markers[row.id].global_position=view.actors[i].global_position+row.p*2.2
