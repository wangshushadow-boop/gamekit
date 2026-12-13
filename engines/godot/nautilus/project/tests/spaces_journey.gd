extends "res://tests/journey.gd"

func key(code:Key,pressed:bool)->void:
	var event:=InputEventKey.new()
	event.physical_keycode=code
	event.pressed=pressed
	root.push_input(event,true)

func position_on_server()->Vector3:
	var id:=int(client.latest.self)
	if client.local_space:return client.local_space.targets[id]
	return client.frame.vec(client.frame.actor_cache[id][7])

func move(kind:int)->bool:
	phase="等待服务端确认移动，空间 %d"%kind
	var start:=position_on_server()
	var previous:=int(client.latest.ack)
	key(KEY_D,true)
	if kind==1:key(KEY_SPACE,true)
	return await until(func():
		if int(client.latest.ack)<=previous:return false
		var delta:=position_on_server()-start
		if kind==0:return delta.length()>.15
		if delta.x<=.15 or (delta.y<=.15 if kind==1 else not is_zero_approx(delta.y)):return false
		var actor:Node3D=client.local_space.actors[int(client.latest.self)]
		return actor.position.x>start.x+.1)

func switch_space(kind:int,home:int)->bool:
	phase="星图选择空间 %d"%kind
	var epoch:=int(client.latest.epoch)
	var old_space:int=client.local_space.get_instance_id() if client.local_space else 0
	# 移动中打开星图，再释放按键，确保输入不会延续到下一实例。
	key(KEY_M,true)
	key(KEY_M,false)
	var map=client.menu.star_map
	if not map.is_visible_in_tree() or not client.bindings.held.is_empty():return false
	key(KEY_D,false)
	key(KEY_SPACE,false)
	var entries=map.destinations
	var address:=""
	for i in entries.item_count:
		var target:String=entries.get_item_metadata(i)
		if kind==0:
			if target!="%d 0"%home:continue
		elif not entries.get_item_text(i).contains(["","太空","主城","副本"][kind]):continue
		address=target
		entries.select(i)
		entries.item_selected.emit(i)
		break
	if address.is_empty() or map.travel.disabled:return false
	map.travel.pressed.emit()
	var serial:=int(client.assets.travel_command)
	if not serial or not map.travel.disabled:return false
	map.travel.pressed.emit()
	if client.sequence!=serial:return false
	phase="等待旅行回执 "+address
	if not await until(func():return not client.assets.travel_command and not panel.rows.is_empty()):return false
	var packet:Dictionary=client.latest
	if int(packet.epoch)!=epoch+1 or int(packet.scene_kind)!=kind or int(packet.reliable_ack)<serial:return false
	if client.menu.modal_visible() or client.menu.hud.visible or client.capture:return false
	if not client.pending.is_empty() or not client.markers.is_empty() or not client.motion_channel.tracks.is_empty():return false
	if old_space and is_instance_id_valid(old_space):return false
	print("SPACE_OK ",kind," · 实例 ",packet.instance_id," · 代次 ",packet.epoch)
	if kind==0:
		return int(packet.planet_id)==home and not client.local_space and client.view.visible and client.player_hud.visible and client.view.camera.is_current()
	if address!="0 %d"%packet.instance_id or client.view.visible or client.player_hud.visible:return false
	if not client.frame.actor_cache.is_empty() or client.frame.timeline.confirmed_tick!=-1:return false
	var space=client.local_space
	return space and space.camera.is_current() and space.actors.size()==1 and space.actors.has(int(packet.self)) and space.timeline.kind==kind

func play()->bool:
	if int(client.latest.scene_kind)!=0:return false
	phase="地表快捷键与设置面板的输入隔离"
	for shortcut in [KEY_H,KEY_T]:
		key(shortcut,true)
		key(shortcut,false)
		if not client.menu.hud.is_visible_in_tree():return false
		client.menu.close_menu()
	key(KEY_F10,true)
	key(KEY_F10,false)
	key(KEY_D,true)
	if not client.player_hud.settings.is_visible_in_tree() or not client.bindings.held.is_empty():return false
	key(KEY_D,false)
	key(KEY_ESCAPE,true)
	key(KEY_ESCAPE,false)
	if client.player_hud.settings_overlay.visible:return false
	key(KEY_V,true)
	key(KEY_V,false)
	if client.view.wanted<=60:return false
	key(KEY_HOME,true)
	key(KEY_HOME,false)
	if client.view.wanted>=60:return false
	var home:=int(client.latest.planet_id)
	var original:=int(client.latest.instance_id)
	var surface_actor:=int(client.view.actors[0].get_instance_id())
	for kind in [1,2,3,0]:
		if not await move(int(client.latest.scene_kind)):return false
		if not await switch_space(kind,home):return false
	if int(client.latest.instance_id)!=original or is_instance_id_valid(surface_actor):return false
	return await move(0)
