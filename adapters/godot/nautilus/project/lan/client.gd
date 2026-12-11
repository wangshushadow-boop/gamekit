extends "res://player_controls.gd"

const CursorStyle=preload("res://ui/cursor.gd")
const Discovery=preload("world_discovery.gd")
var discovery=Discovery.new()
var reticle:=preload("res://ui/bow_reticle.gd").new()
var tools_menu:=Button.new()
var capture:=false
var frame=preload("frame.gd").new()
var motion_channel=preload("motion_channel.gd").new()
var peer:=StreamPeerTCP.new()
var buffer:=PackedByteArray()
var latest:Dictionary={}
var sequence:=0
var asset_commands:=PackedStringArray()
var world_asset_actions:=PackedInt32Array()
var asset_pending:=0
var asset_notice:=""
var next_input:=0
var deadline:=0
var joined:=false
var join_ticket:=""
var login:=VBoxContainer.new()
var hud:=VBoxContainer.new()
var player_hud:=preload("res://hud.gd").new()
var status:=Label.new()
var bag:=OptionButton.new()
var building:=OptionButton.new()
var craft_button:Button
var place_button:Button
var facility_choice:=OptionButton.new()
var production_choice:=OptionButton.new()
var stored_choice:=OptionButton.new()
var transfer_amount:=SpinBox.new()
var access_scope:=OptionButton.new()
var access_member:=LineEdit.new()
var access_rights:=SpinBox.new()
var facility_buttons:Dictionary={}
var facility_label:=Label.new()
var organization_label:=Label.new()
var organization_target:=LineEdit.new()
var organization_rights:=SpinBox.new()
var facility_panel:=VBoxContainer.new()
var destinations:=OptionButton.new()
var planets:Array=[]
var markers:Dictionary={}
var character_name:=LineEdit.new()
var login_key:=""
var profile_path:=""

func button(parent:Control,title:String,callback:Callable)->Button:
	var b:=Button.new()
	b.text=title
	b.focus_mode=Control.FOCUS_NONE
	b.pressed.connect(callback)
	parent.add_child(b)
	return b

var window_layout=preload("res://ui/window_layout.gd").new()
var tuning:=preload("res://ui/tuning.gd").new()
var game:NautilusBridge:
	get:return frame.catalog
var ready_to_play:bool:
	get:return not latest.is_empty()

func data_root()->String:
	return preload("res://data_paths.gd").data_root()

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
	add_child(view)
	tuning.game_scene=self
	tuning.network_client=true
	add_child(tuning)
	add_child(player_hud)
	player_hud.add_child(reticle)
	player_hud.quickbar.inventory=player_hud.bag
	player_hud.quickbar.bind_requested.connect(func(slot,item):send("K","%d %d"%[slot,item]))
	player_hud.quickbar.swap_requested.connect(func(first,second):send("W","%d %d"%[first,second]))
	player_hud.settings_button.hide()
	player_hud.hide()
	player_hud.bag.equip_requested.connect(func(id,slot):send("E","%d %d"%[id,slot]))
	player_hud.bag.unequip_requested.connect(func(slot,index,cell):send("U","%d %d %d"%[slot,index,cell]))
	player_hud.bag.move_requested.connect(func(id,index,cell):send("M","%d %d %d"%[id,index,cell]))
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
	button(travel,"前往星球",func():
		if destinations.selected>=0:
			send("V","%d %d"%[latest.universe_id,destinations.get_item_metadata(destinations.selected)]))
	button(hud,"背包",toggle_inventory)
	hud.add_child(bag)
	bag.focus_mode=Control.FOCUS_NONE
	var trade:=HBoxContainer.new()
	hud.add_child(trade)
	button(trade,"换主手",switch_item)
	button(trade,"采木",func():pending.append(10))
	button(trade,"采石",func():pending.append(11))
	button(trade,"买种子",func():pending.append(7))
	button(trade,"卖浆果",func():pending.append(6))
	var row:=HBoxContainer.new()
	hud.add_child(row)
	row.add_child(building)
	building.focus_mode=Control.FOCUS_NONE
	craft_button=button(row,"制作",func():send("C",str(building.get_selected_id())))
	var placement_scope:=OptionButton.new()
	for title in ["公共","私人","共享"]:placement_scope.add_item(title)
	row.add_child(placement_scope)
	place_button=button(row,"放置",func():send("B","%d %d"%[building.get_selected_id(),placement_scope.selected]))
	refresh_build_catalog([])
	setup_facilities(hud)
	setup_organization(hud)
	var invite:=Button.new()
	invite.text="复制网页加入码"
	invite.pressed.connect(func():DisplayServer.clipboard_set(discovery.public_ticket))
	hud.add_child(invite)
	hud.visibility_changed.connect(func():invite.visible=discovery.state==Discovery.HOST)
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

func find_world()->void:
	if deadline:return
	var name_bytes:=character_name.text.strip_edges().to_utf8_buffer()
	if name_bytes.is_empty() or name_bytes.size()>64:
		status.text="请输入角色名，最多 64 个 UTF-8 字节"
		return
	# 每个本地角色档案拥有独立随机凭证，不能由角色名推导。
	profile_path="user://identity_"+name_bytes.hex_encode()+".key"
	if FileAccess.file_exists(profile_path):
		login_key=FileAccess.get_file_as_string(profile_path).strip_edges()
	else:
		login_key=Crypto.new().generate_random_bytes(32).hex_encode()
		var file:=FileAccess.open(profile_path,FileAccess.WRITE)
		if file==null:
			status.text="无法保存登录凭证"
			return
		file.store_string(login_key)
		file.close()
	if login_key.length()!=64 or not login_key.is_valid_hex_number():
		status.text="角色登录凭证无效，请恢复本地身份文件"
		return
	if tuning.has_meta("previous_world"):
		get_tree().set_meta("nautilus_join_name",character_name.text)
		get_tree().reload_current_scene()
		return
	login.hide()
	status.text="正在寻找局域网世界…"
	discovery.start(not ("--client" in OS.get_cmdline_user_args()))

func join_server(host:String,number:int,ticket:String)->void:
	if ticket.length()!=32 or not ticket.is_valid_hex_number():
		status.text="加入码需要 32 位十六进制字符"
		return
	if login_key.is_empty():
		stop("请输入角色名后登录")
		return
	join_ticket=ticket
	if peer.connect_to_host(host,number)!=OK:
		stop("连接服务器失败")
		return
	login.hide()
	status.text="正在连接…"
	deadline=Time.get_ticks_msec()+10000

func stop(reason:String)->void:
	discovery.close()
	latest={}
	if tuning.connected:tuning.set_meta("previous_world",true)
	tuning.clear_rules()
	for marker in markers.values():marker.queue_free()
	markers.clear()
	release_mouse()
	motion_channel.close()
	peer.disconnect_from_host()
	deadline=0
	joined=false
	sequence=0
	asset_pending=0
	asset_notice=""
	buffer.clear()
	frame.impacts.clear()
	view.hide()
	player_hud.panel.hide()
	player_hud.hide()
	hud.hide()
	tools_menu.hide()
	tools_menu.set_pressed_no_signal(false)
	next_input=0
	login.show()
	status.text=reason

# 以本地身份档案和持久世界 UUID 隔离待确认操作；先落盘，再发送。
func pending_path()->String:
	return profile_path+"."+str(latest.world_id)+".pending.json"

func persist_pending(record:Dictionary)->bool:
	var path:=pending_path()
	var tmp:=path+".tmp"
	var file:=FileAccess.open(tmp,FileAccess.WRITE)
	if file==null:return false
	file.store_string(JSON.stringify(record))
	file.flush()
	if file.get_error()!=OK:
		file.close()
		return false
	file.close()
	return DirAccess.rename_absolute(ProjectSettings.globalize_path(tmp),ProjectSettings.globalize_path(path))==OK

func send_pending(record:Dictionary)->void:
	asset_pending=int(record.serial)
	sequence+=1
	var line:="%d %d %d Q %d %d %s %s"%[latest.universe_id,latest.scene_id,latest.epoch,sequence,asset_pending,str(record.kind),str(record.args)]
	if peer.put_data((line.strip_edges()+"\n").to_utf8_buffer())!=OK:
		stop("发送资产事务失败；待确认请求已保存")

func restore_pending()->void:
	if not FileAccess.file_exists(pending_path()):return
	var record:Variant=JSON.parse_string(FileAccess.get_file_as_string(pending_path()))
	if not record is Dictionary or not record.has_all(["world_id","universe_id","scene_id","serial","kind","args"]):
		asset_pending=-1
		asset_notice="待确认档案损坏，禁止提交新事务"
		return
	var serial:=int(record.serial)
	if str(record.world_id)!=str(latest.world_id) or int(record.universe_id)!=int(latest.universe_id) or int(record.scene_id)!=int(latest.scene_id) or serial<1 or serial>int(latest.asset_seq)+1 or not str(record.kind) in asset_commands or not record.args is String:
		asset_pending=-1
		asset_notice="待确认请求与当前场景不匹配，请核对原世界档案"
		return
	send_pending(record)

func send(kind:String,args:String,continuous:bool=false)->void:
	if latest.is_empty():return
	var asset:bool=kind in asset_commands
	if (asset or kind=="V") and asset_pending:
		status.text="等待上次资产事务确认"
		return
	if asset:
		var record:Dictionary={"world_id":str(latest.world_id),"universe_id":int(latest.universe_id),"scene_id":int(latest.scene_id),"serial":int(latest.get("asset_seq",0))+1,"kind":kind,"args":args}
		if not persist_pending(record):
			status.text="无法持久化待确认事务，未发送"
			return
		send_pending(record)
		return
	sequence+=1
	var line:="%d %d %d %s %d %s"%[latest.universe_id,latest.scene_id,latest.epoch,kind,sequence,args]
	if continuous and motion_channel.send_move(line):return
	if kind=="X":
		frame.cancel_prediction(sequence)
	if kind=="S":frame.predict(sequence,Vector3.ZERO,Vector3.ZERO,frame.timeline.held_flags,0,0,int(args))
	if peer.put_data((line+"\n").to_utf8_buffer())!=OK:stop("发送失败，请重连")

func send_motion(move:Vector3,face:Vector3,flags:int,action:int)->void:
	if action in world_asset_actions:
		send("J",str(action))
		return
	var target:int=view.lock_id if action in [3,20,22,29,30,32] and view.lock_target>=0 else 0
	# 举盾、瞄准等持续动作的边沿也走可靠通道，普通移动仍走 UDP。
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
			send("O","%d %d %d"%[action,target,int(organization_rights.value)]))

func refresh_build_catalog(catalog:Array)->void:
	var selected:=building.get_selected_id()
	building.clear()
	for entry in catalog:
		building.add_item(str(entry.name),int(entry.kind))
		if int(entry.kind)==selected:building.select(building.item_count-1)
	craft_button.disabled=building.selected<0
	place_button.disabled=building.selected<0

func setup_facilities(parent:Control)->void:
	parent.add_child(facility_panel)
	facility_panel.add_child(facility_choice)
	facility_panel.add_child(facility_label)
	facility_panel.add_child(production_choice)
	production_choice.item_selected.connect(func(_i):refresh_facility_controls())
	facility_panel.add_child(stored_choice)
	transfer_amount.min_value=1
	transfer_amount.max_value=999
	transfer_amount.value=1
	facility_panel.add_child(transfer_amount)
	var operations:=HBoxContainer.new()
	facility_panel.add_child(operations)
	for entry in [[1,"存入"],[2,"取出"],[3,"开始生产"],[4,"领取产物"],[8,"拆除"],[11,"取消生产"],[12,"升级"]]:
		var action:int=entry[0]
		var b:=Button.new()
		b.text=entry[1]
		b.focus_mode=Control.FOCUS_NONE
		b.pressed.connect(func():facility_command(action))
		operations.add_child(b)
		facility_buttons[action]=b
	var access:=HBoxContainer.new()
	facility_panel.add_child(access)
	for title in ["公共","私人","共享"]:access_scope.add_item(title)
	access.add_child(access_scope)
	access_scope.item_selected.connect(func(_i):refresh_facility_controls())
	var set_scope:=Button.new()
	set_scope.text="设置权限"
	set_scope.pressed.connect(func():facility_command(9))
	access.add_child(set_scope)
	facility_buttons[9]=set_scope
	access_member.placeholder_text="玩家ID"
	access.add_child(access_member)
	access_rights.min_value=0
	access_rights.max_value=63
	access_rights.value=31
	access_rights.tooltip_text="查看1 存入2 取出4 使用8 领取16 拆除32；0撤销"
	access.add_child(access_rights)
	var grant:=Button.new()
	grant.text="授权"
	grant.pressed.connect(func():facility_command(10))
	access.add_child(grant)
	facility_buttons[10]=grant
	facility_choice.item_selected.connect(func(_i):refresh_facility_controls())
	refresh_facility_controls()

func chosen_facility()->Dictionary:
	if facility_choice.selected<0:return {}
	var id:int=facility_choice.get_item_metadata(facility_choice.selected)
	for row in latest.get("facilities",[]):
		if int(row.id)==id:return row
	return {}

func refresh_facilities()->void:
	var selected:int=facility_choice.get_item_metadata(facility_choice.selected) if facility_choice.selected>=0 else 0
	var previous:Array=[]
	for i in facility_choice.item_count:previous.append(facility_choice.get_item_metadata(i))
	var ids:Array=[]
	for row in latest.get("facilities",[]):ids.append(int(row.id))
	if previous!=ids:
		facility_choice.clear()
		for row in latest.get("facilities",[]):
			facility_choice.add_item("%s #%d"%[str(row.name),int(row.id)])
			facility_choice.set_item_metadata(facility_choice.item_count-1,int(row.id))
			if int(row.id)==selected:facility_choice.select(facility_choice.item_count-1)
	refresh_facility_controls()

func refresh_facility_controls()->void:
	var row:=chosen_facility()
	var actions:Dictionary=row.get("actions",{})
	var capability:int=row.get("capability",0)
	var phase:int=row.get("phase",-1)
	var jobs:Array=row.get("jobs",[])
	var selected_id:int=production_choice.get_item_metadata(production_choice.selected) if production_choice.selected>=0 else 0
	var labels:Array=[]
	for entry in jobs:labels.append("#%d · %s ×%d"%[int(entry.id),["","生产中","可领取","排队"][int(entry.phase)],int(entry.output_count)])
	var previous:Array=[]
	for i in production_choice.item_count:previous.append(production_choice.get_item_text(i))
	if labels!=previous:
		production_choice.clear()
		for i in jobs.size():
			production_choice.add_item(labels[i]);production_choice.set_item_metadata(i,int(jobs[i].id))
			if int(jobs[i].id)==selected_id:production_choice.select(i)
	var job:Dictionary=chosen_production(row)
	production_choice.visible=not jobs.is_empty()
	var scope:int=row.get("scope",0)
	facility_label.text="靠近建筑后可操作" if row.is_empty() else "归属 %d · %s · %s"%[int(row.get("organization",0)) if int(row.scope)==2 else int(row.owner),["公共","私人","组织"][scope],["待生产","生产中","可领取","排队"][phase] if phase>=0 and capability==2 else "设施"]
	var item_id:int=stored_choice.get_item_metadata(stored_choice.selected) if stored_choice.selected>=0 else 0
	var items:Array=row.get("items",[])
	while stored_choice.item_count>items.size():stored_choice.remove_item(stored_choice.item_count-1)
	for i in items.size():
		var item:Array=items[i]
		var label:="%s ×%d"%[item[2],int(item[3])]
		if i>=stored_choice.item_count:stored_choice.add_item(label)
		elif stored_choice.get_item_text(i)!=label:stored_choice.set_item_text(i,label)
		stored_choice.set_item_metadata(i,int(item[0]))
		if int(item[0])==item_id:stored_choice.select(i)
	var scopes:=PackedInt32Array(actions.get("scopes",[]))
	for i in access_scope.item_count:access_scope.set_item_disabled(i,i not in scopes)
	if access_scope.selected not in scopes:access_scope.select(-1 if scopes.is_empty() else int(scopes[0]))
	for action in facility_buttons:
		var allowed:=false
		match action:
			1:allowed=bool(actions.get("deposit",false)) and bag.selected>=0
			2:allowed=bool(actions.get("withdraw",false)) and stored_choice.selected>=0
			3:allowed=bool(actions.get("start_job",false))
			4:allowed=bool(job.get("claimable",false))
			8:allowed=bool(actions.get("remove",false))
			9:allowed=access_scope.selected in scopes
			10:allowed=bool(actions.get("grant",false))
			11:allowed=bool(job.get("cancellable",false))
			12:allowed=bool(actions.get("upgrade",false))
		facility_buttons[action].disabled=not allowed

func chosen_production(row:Dictionary)->Dictionary:
	if production_choice.selected<0:return {}
	var id:int=production_choice.get_item_metadata(production_choice.selected)
	for job in row.get("jobs",[]):
		if int(job.id)==id:return job
	return {}

func facility_command(action:int)->void:
	var row:=chosen_facility()
	if row.is_empty():return
	var id:int=row.id
	if action==12:send("L","%d %d"%[id,int(row.revision)]);return
	if action==8:send("R",str(id));return
	if action==9:send("P","%d %d %d"%[id,access_scope.selected,int(row.revision)]);return
	if action==10:send("G","%d %d %d %d"%[id,access_member.text.to_int(),int(access_rights.value),int(row.revision)]);return
	var item:=0
	var quantity:=0
	if action==1:
		if bag.selected<0:return
		item=int(bag.get_item_metadata(bag.selected))
		quantity=int(transfer_amount.value)
	elif action==2:
		if stored_choice.selected<0:return
		item=int(stored_choice.get_item_metadata(stored_choice.selected))
		quantity=int(transfer_amount.value)
	elif action in [4,11]:item=int(chosen_production(row).get("id",0))
	send("F","%d %d %d %d"%[id,8 if action==11 else action,item,quantity])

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

func _input(event:InputEvent)->void:
	if event is InputEventKey and event.physical_keycode==KEY_F8 and event.pressed:
		get_viewport().set_input_as_handled()
		if not event.echo:
			if tuning.visible:tuning.hide()
			else:
				release_mouse()
				tuning.open_panel()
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
	if latest.is_empty() or not event.is_pressed():return
	if event is InputEventMouseButton and bindings.action_for(bindings.token(event))=="inventory":
		toggle_inventory()
		get_viewport().set_input_as_handled()
		return
	if player_hud.panel.visible:return
	if event is InputEventMouseButton and event.button_index==MOUSE_BUTTON_LEFT and view.distance>=60:
		var star:int=view.pick_star(event.position)
		if star:
			send("V","%d %d"%[latest.universe_id,star])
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

func refresh_view()->void:
	view.rebuild(frame.state,frame.terrain,frame.scenery,planets,true)
	view.draw_state(frame.state,0.0)

func receive(packet:Dictionary)->void:
	if packet.has("realtime"):motion_channel.start(peer.get_connected_host(),peer.get_connected_port(),packet.realtime)
	var first:bool=latest.is_empty()
	var baseline:bool=first or packet.epoch!=latest.epoch
	if baseline:
		if not packet.has_all(["map","destinations"]):
			stop("缺少星图或场景基线")
			return
		latest={}
		release_mouse()
		motion_channel.clear_tracks()
		frame.terrain.clear()
		frame.impacts.clear()
		for marker in markers.values():marker.queue_free()
		markers.clear()
		planets.clear()
		destinations.clear()
		for row in packet.destinations:
			planets.append({"id":int(row.id),"style":int(row.style),"position":Vector3(row.x,row.y,row.z)})
			destinations.add_item("星球 %d"%int(row.id))
			destinations.set_item_metadata(destinations.item_count-1,int(row.id))
			if int(row.id)==int(packet.planet_id):destinations.select(destinations.item_count-1)
	if packet.has("map"):
		if not packet.get("asset_commands") is Array or not packet.get("world_asset_actions") is Array:
			stop("缺少服务端资产命令目录")
			return
		asset_commands=PackedStringArray(packet.asset_commands)
		world_asset_actions=PackedInt32Array(packet.world_asset_actions)
		refresh_build_catalog(packet.map.build_catalog)
	motion_channel.merge(packet)
	var previous:Array=frame.state.actors
	if not frame.apply(packet):
		stop("星球配置不同，请使用同一版本")
		return
	var state:Dictionary=frame.state
	if latest.is_empty():
		view.show()
		player_hud.show()
		if player_hud.figures.is_empty():player_hud.setup_preview(view.art)
		view.rebuild(state,frame.terrain,frame.scenery,planets)
	elif not packet.entered.is_empty() or not packet.left.is_empty():
		view.sync_roster(previous,state.actors)
	if player_hud.panel.visible and (latest.is_empty() or latest.items!=packet.items or latest.bag_names!=packet.bag_names):
		player_hud.bag.draw_inventory(frame.inventory(packet))
	player_hud.draw_personal_state(state)
	player_hud.quickbar.visible=view.distance<60
	if player_hud.quickbar.visible:
		player_hud.quickbar.render(state.quickbar,int(state.secondary_binding.kind)==2,bindings.current,player_hud.panel.visible)
	for impact in packet.impacts:
		if int(impact[3])==int(packet["self"]) and (int(impact[8])&1)!=0:
			player_hud.notice("完美格挡" if (int(impact[8])&128)!=0 else "格挡成功 · 损失 %.1f 点生命"%impact[7])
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
	if first:restore_pending()
	if latest.is_empty():return
	if asset_pending>0 and int(packet.get("asset_reply_seq",0))==asset_pending:
		var result:=int(packet.get("asset_reply_result",-1))
		if DirAccess.remove_absolute(ProjectSettings.globalize_path(pending_path()))!=OK:
			asset_notice="事务已确认，但待确认档案清理失败"
			asset_pending=-1
		else:
			asset_pending=0
			asset_notice="资产事务结果 %d"%result
	refresh_facilities()
	var org:Dictionary=packet.get("organization",{})
	organization_label.text="组织 %d · 权限 %d · 邀请 %d"%[int(org.get("id",0)),int(org.get("rights",0)),int(org.get("invite",0))]
	if packet.has("live_rules"):
		if not tuning.sync_rules(packet.live_rules,int(packet.seat)==1,int(packet.tuning_ack),str(packet.tuning_error).hex_decode().get_string_from_utf8()):
			stop("本机无法加载服务端配置："+tuning.status.text)
			return
	tools_menu.show()
	var result:String={0:"",8:"无法前往所选星球",24:"已制作",25:"材料不足",26:"位置受阻",27:"已建造",28:"已拆除",31:"无建筑操作权限",16:"状态已变化，请刷新"}.get(int(packet.result),"操作未完成")
	status.text="星球 %d · 玩家 %d · 金币 %d · 本星球 %d 人"%[int(packet.planet_id),int(packet.get("player_id",0)),int(packet.gold),int(packet.online_count)]
	if not markers.is_empty():status.text+=" · %d 位队友在附近"%markers.size()
	if not result.is_empty():status.text+="\n"+result
	if not asset_notice.is_empty():status.text+="\n"+asset_notice
	deadline=Time.get_ticks_msec()+10000

func _process(dt:float)->void:
	discovery.poll(not latest.is_empty())
	if not deadline:return
	peer.poll()
	var now:=Time.get_ticks_msec()
	if now>deadline or peer.get_status() in [StreamPeerTCP.STATUS_ERROR,StreamPeerTCP.STATUS_NONE]:
		stop("与世界的连接已断开，可重新寻找")
		return
	if peer.get_status()!=StreamPeerTCP.STATUS_CONNECTED:return
	if not joined:
		joined=true
		peer.set_no_delay(true)
		peer.put_data(("JOIN2 "+join_ticket+" "+login_key+"\n").to_utf8_buffer())
	# 先按字节拆行，避免分包截断 UTF-8 物品名。
	var size:=peer.get_available_bytes()
	if size:
		var data:=peer.get_data(mini(size,1048576))
		if data[0]!=OK:
			stop("读取失败")
			return
		buffer.append_array(data[1])
		var end:=buffer.find(10)
		while end>=0:
			var packet:Variant=JSON.parse_string(buffer.slice(0,end).get_string_from_utf8())
			buffer=buffer.slice(end+1)
			if packet is Dictionary and packet.has("motion") and not latest.is_empty():
				# 本机角色只由完整同 tick 权威快照恢复，快速位置包不单独确认动作。
				end=buffer.find(10)
				continue
			if not packet is Dictionary or not packet.has_all(["universe_id","scene_id","epoch","ack","players","attributes","bag_names","bag_slots","friendship","slots","slot_gears","pending_item"]):
				stop("协议不匹配")
				return
			receive(packet)
			end=buffer.find(10)
		if buffer.size()>1048576:stop("数据过长")
	if latest.is_empty():return
	if now>=next_input or not pending.is_empty():
		flush_controls()
		# 保留 20 ms 节拍；60 Hz 渲染下不会每次向后取整成 33 ms。
		if next_input==0 or next_input>now:next_input=now
		next_input=now+20-(now-next_input)%20
	motion_channel.poll(frame,latest)
	var render_time:float=frame.clock()
	frame.interpolate(dt,render_time)
	motion_channel.interpolate(frame,dt)
	var rendered:Dictionary=frame.actions.draw(frame,dt,render_time,motion_channel.tracks)
	view.draw_state(rendered,dt,frame.impacts)
	update_reticle(reticle,rendered.attack)
	frame.impacts.clear()
	for i in range(view.actors.size()-markers.size(),view.actors.size()):
		var row:Dictionary=frame.state.actors[i]
		markers[row.id].global_position=view.actors[i].global_position+row.p*2.2
