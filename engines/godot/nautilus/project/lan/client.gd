extends "res://player_controls.gd"

const CursorStyle=preload("res://ui/cursor.gd")
const Discovery=preload("res://network/world_discovery.gd")
var discovery=Discovery.new()
var reticle:=preload("res://ui/bow_reticle.gd").new()
const ClientMenu=preload("res://ui/client_menu.gd")
var menu:=ClientMenu.new()
var capture:=false
const WorldFrame=preload("res://network/frame.gd")
var frame=WorldFrame.new()
var motion_channel=preload("res://network/motion_channel.gd").new()
var peer=preload("res://network/rtc_session.gd").new()
var latest:Dictionary={}
var sequence:=0
var assets:=preload("res://network/asset_requests.gd").new()
var world_asset_actions:=PackedInt32Array()
var next_input:=0
var deadline:=0
var player_hud:=preload("res://hud.gd").new()
const CartesianView=preload("res://world/cartesian_view.gd")
var local_space:CartesianView
var planets:Array=[]
var markers:Dictionary={}
var login_key:=""
var profile_path:=""
var session:Dictionary={}
var reconnect_button:Button
const PerformancePanel=preload("res://ui/performance_panel.gd")
var performance_panel:PerformancePanel
var next_debug_info:=0

var window_layout=preload("res://ui/window_layout.gd").new()
var client_rules:=preload("res://world/client_rules.gd").new()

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
	player_hud.settings.config=bindings
	player_hud.settings_requested.connect(open_settings)
	player_hud.settings.closed.connect(player_hud.settings_overlay.hide)
	player_hud.hide()
	player_hud.bag.equip_requested.connect(func(id,slot):send_asset("E","%d %d"%[id,slot]))
	player_hud.bag.unequip_requested.connect(func(slot,index,cell):send_asset("U","%d %d %d"%[slot,index,cell]))
	player_hud.bag.move_requested.connect(func(id,index,cell):send_asset("M","%d %d %d"%[id,index,cell]))
	add_child(menu)
	reconnect_button=menu.button(menu.login,"重连原角色",reconnect)
	menu.login.move_child(reconnect_button,0)
	CursorStyle.mark_buttons(reconnect_button)
	reconnect_button.hide()
	menu.login_requested.connect(find_world)
	menu.leave_requested.connect(func():stop("已离开世界"))
	menu.travel_requested.connect(func(destination):send("V","%d %s"%[latest.universe_id,destination]))
	menu.inventory_requested.connect(toggle_inventory)
	menu.switch_requested.connect(switch_item)
	menu.action_requested.connect(func(action):pending.append(action))
	menu.asset_requested.connect(send_asset)
	for modal in [menu.business_center,menu.star_map]:
		modal.visibility_changed.connect(on_modal_changed.bind(modal))
	menu.invite_requested.connect(func():DisplayServer.clipboard_set(discovery.guest_ticket))
	menu.hud.visibility_changed.connect(func():menu.invite.visible=discovery.state==Discovery.HOST and not discovery.development)
	CursorStyle.install()
	get_window().focus_exited.connect(release_mouse)
	if not load_gameplay_input():
		menu.login.hide()
		menu.status.text="无法加载操作配置"
		return
	if not frame.start():
		menu.login.hide()
		menu.status.text="无法加载星球数据"
		return
	discovery.found.connect(join_server)
	discovery.failed.connect(stop)
	discovery.notice.connect(func(message:String):menu.status.text=message)
	menu.status.text="输入角色名，首次登录会创建角色"
	menu.character_name.grab_focus()
	if get_tree().has_meta("nautilus_join_name"):
		menu.character_name.text=get_tree().get_meta("nautilus_join_name")
		get_tree().remove_meta("nautilus_join_name")
		find_world.call_deferred()
	elif discovery.development:
		# 先启动世界与管理通道，仍由玩家选择自己的角色。
		menu.login.hide()
		discovery.start()

func load_identity()->bool:
	var name_bytes:=menu.character_name.text.strip_edges().to_utf8_buffer()
	if name_bytes.is_empty() or name_bytes.size()>64:
		menu.status.text="请输入角色名，最多 64 个 UTF-8 字节"
		return false
	# 每个本地角色档案拥有独立随机凭证，不能由角色名推导。
	var path:="user://identity_"+name_bytes.hex_encode()+".key"
	var key:String
	if FileAccess.file_exists(path):
		key=FileAccess.get_file_as_string(path).strip_edges()
	else:
		key=Crypto.new().generate_random_bytes(32).hex_encode()
		var file:=FileAccess.open(path,FileAccess.WRITE)
		if file==null:
			menu.status.text="无法保存登录凭证"
			return false
		var stored:=file.store_string(key)
		file.flush()
		var saved:=stored and file.get_error()==OK
		file.close()
		if not saved:
			menu.status.text="无法保存登录凭证"
			return false
	if key.length()!=64 or not key.is_valid_hex_number() or key.hex_decode().hex_encode()!=key:
		menu.status.text="角色登录凭证无效，请恢复本地身份文件"
		return false
	# 另选角色失败时仍可用原身份重连。
	profile_path=path
	login_key=key
	return true

func find_world()->void:
	if deadline or not load_identity():return
	# 另选角色或重新发现世界时，从本地默认值开始，避免沿用旧世界的规则。
	if frame.rules.revision>0 or session.has("player_id"):
		get_tree().set_meta("nautilus_join_name",menu.character_name.text)
		get_tree().reload_current_scene()
		return
	menu.login.hide()
	if discovery.development and discovery.state==Discovery.HOST:
		join_server("127.0.0.1",Discovery.GAME_PORT,discovery.owner_ticket)
		return
	menu.status.text="正在加入本机调试世界…" if discovery.local_guest else "正在寻找局域网世界…"
	discovery.start(not ("--client" in OS.get_cmdline_user_args()))

func join_server(host:String,number:int,ticket:String)->void:
	if ticket.length()!=32 or not ticket.is_valid_hex_number():
		stop("加入码需要 32 位十六进制字符")
		return
	if login_key.is_empty():
		if discovery.development:
			menu.login.show()
			menu.character_name.grab_focus()
			menu.status.text="本机调试世界已就绪，请输入角色名"
			return
		stop("请输入角色名后登录")
		return
	session={"host":host,"port":number,"ticket":ticket,"character":menu.character_name.text.strip_edges()}
	connect_peer()

func reconnect()->void:
	if deadline or not session.has("player_id"):return
	# 仅重连原地址，不再参与宿主选举。首帧重新装载全量规则、预测和场景。
	menu.character_name.text=session.character
	frame=WorldFrame.new()
	if not frame.start():
		stop("无法加载星球数据")
		return
	connect_peer()

func connect_peer()->void:
	peer=preload("res://network/rtc_session.gd").new()
	if peer.connect_world(session.host,session.port,session.ticket,login_key)!=OK:
		stop("连接服务器失败",true)
		return
	menu.login.hide()
	reconnect_button.hide()
	menu.status.text="正在重连原角色…" if session.has("player_id") else "正在连接…"
	deadline=Time.get_ticks_msec()+10000

func open_settings()->void:
	if latest.is_empty() or local_space or assets.travel_command:return
	menu.close_menu()
	player_hud.panel.hide()
	release_mouse()
	player_hud.settings_overlay.show()
	player_hud.settings.open()

func on_modal_changed(modal:Control)->void:
	if modal.visible:
		player_hud.panel.hide()
		release_mouse()

func clear_space()->void:
	# 先断开旧地址，清理输入时不能再向离开的实例发停止命令。
	latest={}
	release_mouse()
	next_input=0
	menu.close_menu()
	player_hud.panel.hide()
	if player_hud.settings_overlay.visible:player_hud.settings.close()
	player_hud.feedback.hide()
	reticle.hide()
	motion_channel.clear_tracks()
	for marker in markers.values():marker.queue_free()
	markers.clear()
	planets.clear()
	menu.operations.plot.update_ground({},[])
	menu.operations.wallet.text=""
	frame.reset_surface()
	view.feedback.reset()
	view.enemy_hits.reset()
	view.lock_id=0
	view.lock_target=-1
	view.lock_marker.hide()
	if local_space:
		local_space.hide()
		local_space.queue_free()
		local_space=null
		view.camera.make_current()

func stop(reason:String,allow_retry:bool=false)->void:
	if discovery.development:
		print("[开发] ", "连接未建立" if latest.is_empty() else "离开世界")
		if performance_panel:performance_panel.set_enabled(false,peer)
		view.set_combat_debug(false)
	clear_space()
	# 房主的游戏通道掉线时保留托管进程，其他玩家仍能继续游玩。
	peer.close()
	reconnect_button.visible=allow_retry and session.has("player_id")
	if reconnect_button.visible:
		reconnect_button.text="重连原角色 · "+session.character
	else:
		discovery.close()
		session.clear()
		login_key=""
		profile_path=""
	deadline=0
	sequence=0
	assets.reset()
	world_asset_actions.clear()
	view.hide()
	player_hud.hide()
	menu.operations.refresh([])
	update_transaction()
	menu.tools_menu.hide()
	menu.login.show()
	menu.status.text=reason

func send_asset(kind:String,args:String)->void:
	if latest.is_empty():return
	var error:String=assets.submit(kind,args,latest)
	if not error.is_empty():
		menu.status.text=error
		if not assets.pending:assets.notice=error
	update_transaction()

func update_transaction()->void:
	var busy:=assets.pending!=0 or assets.travel_command!=0
	var notice:String="正在切换场景" if assets.travel_command else assets.notice
	menu.set_transaction(busy,notice)
	player_hud.bag.set_transaction(busy,notice)

func send_asset_envelope(scope:Dictionary,serial:int,kind:String,args:String)->void:
	sequence+=1
	assets.pending_command=sequence
	if not peer.send(scope,sequence,kind,Array(args.split(" ",false)),serial,false):
		stop("发送资产事务失败，待确认请求已保存",true)

func send(kind:String,args:String)->void:
	if latest.is_empty() or (local_space and kind not in ["V","X"]):return
	if assets.travel_command and kind!="V":return
	if kind=="V":
		var error:String=assets.begin_travel(sequence+1)
		if not error.is_empty():
			menu.status.text=error
			return
		update_transaction()
		clear_input()
	sequence+=1
	if kind=="X":
		if local_space:
			if not local_space.timeline.input(sequence,Vector3.ZERO,frame.clock()):
				stop("局部空间停止输入失败")
				return
		else:frame.cancel_prediction(sequence)
	if kind=="S":frame.predict(sequence,Vector3.ZERO,Vector3.ZERO,frame.timeline.held_flags,0,0,int(args))
	if not peer.send(latest,sequence,kind,Array(args.split(" ",false)),0,false):stop("发送失败，请重连",true)

func send_axes(kind:String,fields:Array,fast:bool)->void:
	if latest.is_empty():return
	sequence+=1
	if not peer.send(latest,sequence,kind,fields,0,fast):stop("发送失败，请重连",true)

func send_motion(move:Vector3,face:Vector3,flags:int,action:int)->void:
	if action in world_asset_actions:
		send_asset("J",str(action))
		return
	var target:int=view.lock_id if action in [3,20,22,29,30,32] and view.lock_target>=0 else 0
	# 举盾、瞄准等持续动作的边沿也走可靠通道，普通移动走无序实时通道。
	var edge:bool=((flags^frame.timeline.held_flags)&(1|2|4|8|16|32))!=0
	send_axes("I",[move,face,flags,action,target],action==0 and not edge)
	if not latest.is_empty():frame.predict(sequence,move,face,flags,action,target)

func flush_controls()->void:
	if view.distance<60 and (primary_binding.get("info",{}).get("projectile",false) or secondary_binding.get("info",{}).get("projectile",false)):
		var ray:=aim_ray()
		send_axes("A",[ray[0],ray[1]],pending.is_empty())
		if not latest.is_empty():frame.timeline.aim(sequence,ray[0],ray[1],frame.clock())
	var movement:=movement_direction()
	var flags:=motion_flags(movement)
	var facing:=facing_direction(movement,flags)
	for action in pending:
		send_motion(evade_direction if action in [18,21] else movement,facing,flags,action)
	pending.clear()
	send_motion(movement,facing,flags,0)

func switch_item(index:int)->void:
	if index>=0 and int(latest.items[index][5])==0:
		send("S",str(int(latest.items[index][0])))

func clear_input()->void:
	if capture:
		capture=false
		Input.mouse_mode=Input.MOUSE_MODE_VISIBLE
	bindings.clear()
	gestures.reset()
	pending.clear()
	evade_direction=Vector3.ZERO
	view.set_bow_aim(false)

func release_mouse()->void:
	clear_input()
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
	if latest.is_empty():return
	menu.close_menu()
	player_hud.panel.visible=not player_hud.panel.visible
	if player_hud.panel.visible:player_hud.bag.draw_inventory(frame.inventory(latest))

func update_debug_info()->void:
	var kind:=int(latest.scene_kind)
	var debug=view.combat_debug
	debug.label.visible=kind==0
	debug.session.text="联机调试 · F9\n玩家 %d  |  实体 %d  |  同场 %d 人\n%s · 实例 %d  |  代次 %d\n模拟步 %d  |  配置版本 %d\n移动确认 %d  |  可靠确认 %d"%[
		latest.player_id,latest["self"],latest.online_count,ClientMenu.SPACE_NAMES[kind],latest.instance_id,latest.epoch,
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
	if player_hud.settings_overlay.visible:
		if player_hud.settings.handle(event):get_viewport().set_input_as_handled()
		return
	if menu.modal_visible():
		if event.is_action_pressed("ui_cancel"):
			menu.close_menu()
			get_viewport().set_input_as_handled()
		return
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
	if latest.is_empty() or assets.travel_command:return
	var key:String=bindings.token(event)
	if not local_space and (event is InputEventKey or capture) and event.is_pressed() and not event.is_echo():
		match bindings.action_for(key):
			"settings":
				open_settings()
				get_viewport().set_input_as_handled()
				return
			"home","shop":
				# 联机的家园设施和本地买卖共用世界菜单，均提交给同一资产流水。
				release_mouse()
				player_hud.panel.hide()
				menu.tools_menu.button_pressed=true
				get_viewport().set_input_as_handled()
				return
			"overview","surface_view":
				release_mouse()
				menu.close_menu()
				player_hud.panel.hide()
				if bindings.action_for(key)=="overview":view.overview()
				else:view.wanted=WorldView.HOME_DISTANCE
				get_viewport().set_input_as_handled()
				return
	if (event is InputEventKey or capture) and event.is_action_pressed("star_map"):
		menu.toggle_star_map()
		get_viewport().set_input_as_handled()
		return
	if local_space:
		if event.is_action_pressed("ui_cancel"):
			menu.toggle_menu()
		elif event is InputEventKey and not event.echo:
			var action:String=bindings.action_for(key)
			if action not in DIRECTIONS and action not in ["jump","crouch"]:return
			if event.pressed:bindings.down(key)
			else:bindings.up(key)
			next_input=0
		else:return
		get_viewport().set_input_as_handled()
		return
	if (event is InputEventKey or (capture and event is InputEventMouseButton)) and bindings.action_for(key)=="inventory" and event.is_pressed():
		if not event.is_echo():toggle_inventory()
	elif bindings.held.has(key) and not event.is_pressed():
		if release_gameplay_key(key,true):send("X","")
		next_input=0
	elif event is InputEventKey and event.physical_keycode==KEY_ESCAPE and event.pressed:
		if not event.is_echo():
			release_mouse()
			if latest.is_empty():return
			if player_hud.panel.visible:player_hud.panel.hide()
			else:menu.toggle_menu()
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
	if latest.is_empty() or assets.travel_command or menu.modal_visible() or player_hud.settings_overlay.visible or not event.is_pressed():return
	if event is InputEventMouseButton and event.is_action_pressed("star_map"):
		menu.toggle_star_map()
		get_viewport().set_input_as_handled()
		return
	if local_space:return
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
		menu.close_menu()
		capture=true
		Input.mouse_mode=Input.MOUSE_MODE_CAPTURED
		var key:String=bindings.token(event)
		press_gameplay(bindings.action_for(key),key,false,true)
		next_input=0
		get_viewport().set_input_as_handled()

func receive(packet:Dictionary)->bool:
	var delivery:=WorldFrame.delivery(packet,latest)
	# 已消费的帧只完成这次可靠交付，不重复应用资产回执、动作或场景。
	if delivery==WorldFrame.Delivery.STALE:return true
	if delivery==WorldFrame.Delivery.INVALID:
		stop("场景或确认序号与当前连接不一致")
		return false
	var first:bool=latest.is_empty()
	# 登录凭证和加入码只在本次会话内复用。核对身份后才能读取并重发本地待确认请求。
	if not packet.has("world_id") or (session.has("player_id") and (packet.world_id!=session.world_id or packet.player_id!=session.player_id)):
		stop("世界或角色身份已变化，请重新登录")
		return false
	if first:
		session.world_id=packet.world_id
		session.player_id=packet.player_id
	var baseline:=delivery==WorldFrame.Delivery.BASELINE
	if baseline:
		if not packet.has_all(["routes","destinations","scene_kind"]) or (int(packet.scene_kind)==0 and not packet.has("map")):
			stop("缺少星图或场景基线")
			return false
		clear_space()
		if int(packet.scene_kind)!=0:
			view.hide()
			player_hud.hide()
			local_space=CartesianView.new()
			add_child(local_space)
			local_space.build(int(packet.scene_kind))
		if not packet.get("asset_commands") is Array or not packet.get("world_asset_actions") is Array:
			stop("缺少服务端资产命令目录")
			return false
		assets.commands=PackedStringArray(packet.asset_commands)
		world_asset_actions=PackedInt32Array(packet.world_asset_actions)
	var refresh_chart:=packet.has("destinations") or packet.has("routes")
	if refresh_chart:
		if not packet.get("destinations") is Array or not packet.get("routes") is Array:
			stop("星图目录不完整")
			return false
		planets.clear()
		menu.refresh_destinations(packet)
		for row in packet.destinations:
			planets.append({"id":int(row.id),"style":int(row.style),"planet_type_id":int(row.planet_type_id),"position":Vector3(row.x,row.y,row.z)})
	# 账本属于整个会话。所有空间先恢复和消费回执，再进入各自的画面更新。
	if first:
		assets.restore(profile_path,packet)
		if not deadline:return false
	assets.acknowledge(packet)
	# 业务目录按低频可靠帧刷新，未携带目录的帧只更新回执。
	if packet.has("operations"):menu.operations.refresh(packet.operations)
	if packet.has("gold"):menu.operations.wallet.text="%d 金币  "%int(packet.gold)
	update_transaction()
	var previous:Array=frame.state.actors
	var previous_collision:=int(frame.state.get("collision_revision",-1))
	if not frame.apply(packet):
		stop("场景配置不同，请使用同一版本")
		return false
	if not local_space:motion_channel.merge(packet)
	if not client_rules.apply(self,frame.rules.changed):
		stop("本机无法加载服务端配置："+client_rules.error)
		return false
	if discovery.development:
		if baseline:
			print("[开发] %s · 玩家 %d · 实例 %d"%["登录" if first else "旅行",packet.player_id,packet.instance_id])
			next_debug_info=0
		if not frame.rules.changed.is_empty():print("[开发] 已应用配置版本 ",int(packet.rules_revision))
	if local_space:
		if not local_space.sync(packet,frame.clock()):
			stop("局部空间快照与本机模拟不一致")
			return false
		latest=packet
		menu.show_space(packet,assets.notice)
		deadline=Time.get_ticks_msec()+10000
		return true
	if packet.has("map"):
		for building in packet.map.build_catalog:
			if not view.art.building_visuals.has(str(int(building.kind))):
				stop("缺少建筑 %d 的外观，请核对客户端表现配置"%int(building.kind))
				return false
		menu.facilities.refresh_build_catalog(packet.map.build_catalog)
	var state:Dictionary=frame.state
	# 同一分线内改地也会刷新地形；保持相机，避免画面仍沿用旧地表。
	var rebuilt:bool=baseline or client_rules.rebuild or int(state.collision_revision)!=previous_collision
	if rebuilt:
		view.show()
		player_hud.show()
		if player_hud.figures.is_empty() or client_rules.rebuild:player_hud.setup_preview(view.art)
		view.rebuild(state,frame.terrain,frame.scenery,planets,not baseline)
		client_rules.rebuild=false
	else:
		if refresh_chart:view.refresh_stars(state,planets)
		if not packet.entered.is_empty() or not packet.left.is_empty():
			view.sync_roster(previous,state.actors)
	if rebuilt or packet.has("sites"):
		if not view.surface.sync_sites(state,frame.terrain):
			stop("经营建筑与本地外观目录不一致")
			return false
		menu.operations.plot.update_ground(frame.terrain,state.sites)
	if player_hud.panel.visible and (latest.is_empty() or latest.items!=packet.items or latest.bag_names!=packet.bag_names):
		player_hud.bag.draw_inventory(frame.inventory(packet))
	player_hud.draw_personal_state(state)
	player_hud.quickbar.visible=view.distance<60
	if player_hud.quickbar.visible:
		player_hud.quickbar.render(state.quickbar,int(state.secondary_binding.kind)==2,bindings.current,player_hud.panel.visible)
	if latest.is_empty() or latest.items!=packet.items:
		menu.refresh_bag(packet.items)
	if baseline and int(packet.epoch)==1:
		print("Nautilus LAN connected (seat %d)" % int(packet.seat))

	var players:=PackedInt64Array(packet.players)
	for id in markers.keys():
		if id not in players:
			markers[id].queue_free()
			markers.erase(id)
	for row in state.actors:
		if row.id==int(packet["self"]) or row.id not in players:continue
		if not markers.has(row.id):
			var label:=Label3D.new()
			label.billboard=BaseMaterial3D.BILLBOARD_ENABLED
			view.add_child(label)
			markers[row.id]=label
		var marker:Label3D=markers[row.id]
		marker.modulate=Color.SALMON if row.attackable else Color.AQUAMARINE
		marker.text="敌方玩家" if row.attackable else "玩家"
	update_hand_bindings(state,true)
	latest=packet
	menu.show_surface(packet,markers.size(),assets.notice)
	deadline=Time.get_ticks_msec()+10000
	return true

func _process(dt:float)->void:
	discovery.poll(session.has("player_id"))
	if not deadline:return
	var now:=Time.get_ticks_msec()
	if now>deadline:
		stop("等待世界响应超时",true)
		return
	if not peer.poll():
		stop("与世界的连接已断开" if not latest.is_empty() else "连接失败，请检查世界是否在线或角色是否已登录",true)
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
				continue
			if not receive(packet) or not deadline:return
			if not peer.acknowledge(packet):
				stop("场景确认发送失败，请重连",true)
				return
	if latest.is_empty():return
	if performance_panel and performance_panel.visible:performance_panel.sample(self,dt)
	if view.combat_debug.enabled and now>=next_debug_info:update_debug_info()
	var active:=not menu.modal_visible() and not assets.travel_command
	if local_space:
		if active and now>=next_input:
			var y:=0
			if int(latest.scene_kind)==1:y=int(bindings.pressed("jump"))-int(bindings.pressed("crouch"))
			var x:=int(bindings.pressed("move_right"))-int(bindings.pressed("move_left"))
			var z:=int(bindings.pressed("walk_back"))-int(bindings.pressed("walk_forward"))
			var direction:=Vector3(x,y,z).normalized()
			send_axes("I",[direction,direction,0,0,0],true)
			if not local_space:return
			if not local_space.timeline.input(sequence,direction,frame.clock()):
				stop("局部空间移动输入失败")
				return
			next_input=now+40
		if not local_space.follow(int(latest.self),dt,frame.clock()):
			stop("局部空间预测失败")
		return
	if active and (now>=next_input or not pending.is_empty()):
		flush_controls()
		if latest.is_empty():return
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
