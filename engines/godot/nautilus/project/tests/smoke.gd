extends SceneTree

func _initialize()->void:
	call_deferred("run")

func check_camera(client)->bool:
	if client.menu.bag.mouse_default_cursor_shape!=Control.CURSOR_POINTING_HAND:return false
	var click:=InputEventMouseButton.new()
	click.position=root.get_visible_rect().size*.9
	click.button_index=MOUSE_BUTTON_MIDDLE
	click.pressed=true
	root.push_input(click,true)
	if not client.capture:return false
	var yaw:float=client.view.yaw
	var pitch:float=client.view.pitch
	var motion:=InputEventMouseMotion.new()
	motion.position=click.position
	motion.relative=Vector2(30,-20)
	root.push_input(motion,true)
	if is_equal_approx(client.view.yaw,yaw) or is_equal_approx(client.view.pitch,pitch):return false
	var distance:float=client.view.wanted
	click.button_index=MOUSE_BUTTON_WHEEL_UP
	root.push_input(click,true)
	if client.view.wanted>=distance:return false
	var esc:=InputEventKey.new()
	esc.physical_keycode=KEY_ESCAPE
	esc.pressed=true
	root.push_input(esc,true)
	yaw=client.view.yaw
	root.push_input(motion,true)
	return not client.capture and is_equal_approx(client.view.yaw,yaw)

func key_event(code:Key,pressed:bool)->void:
	var key:=InputEventKey.new()
	key.physical_keycode=code
	key.pressed=pressed
	root.push_input(key,true)

func mouse_event(button:MouseButton,pressed:bool)->void:
	var click:=InputEventMouseButton.new()
	click.position=root.get_visible_rect().size*.9
	click.button_index=button
	click.pressed=pressed
	root.push_input(click,true)

func see_pose(client,condition:Callable)->bool:
	var until:=Time.get_ticks_msec()+3000
	while Time.get_ticks_msec()<until:
		await process_frame
		if client.latest.is_empty():break
		if condition.call(client.frame.state):return true
	return false

func check_inventory(client)->bool:
	var hud=client.player_hud
	if not hud.compact.is_visible_in_tree():return false
	key_event(KEY_B,true)
	key_event(KEY_B,false)
	if not hud.panel.is_visible_in_tree() or client.capture:return false
	if hud.bag.inventory.items.size()!=client.latest.items.size():return false
	if not is_equal_approx(hud.health_bar.value,client.frame.state.attributes.health):return false
	key_event(KEY_TAB,true)
	key_event(KEY_TAB,false)
	return not hud.panel.visible

func guest_controls(client)->bool:
	# 镜头已偏转。先检查四个键的本地方向，再用服务端脚底坐标验证 D 确实横移。
	var forward:Vector3=client.view.camera_forward()
	var right:=forward.cross(client.view.up_before).normalized()
	for pair in [[KEY_W,forward],[KEY_A,-right],[KEY_S,-forward],[KEY_D,right]]:
		key_event(pair[0],true)
		if client.movement_direction().dot(pair[1])<.99:return false
		key_event(pair[0],false)
	# 手势按实际毫秒计时，场景加载帧的耗时不属于两次按键之间的间隔。
	var next_press:int=Time.get_ticks_msec()+client.gestures.double_tap_window_ms+1
	while Time.get_ticks_msec()<next_press:await process_frame
	var start:Vector3=client.frame.state.world_origin
	key_event(KEY_D,true)
	var moved:bool=await see_pose(client,func(s):return (s.world_origin-start).dot(right)>.25)
	# 同一网络快照重复绘制时要保持步态，随后动画时钟和可见腿骨都要向前推进。
	if moved:
		client.view.draw_state(client.frame.state,.005)
		client.view.draw_state(client.frame.state,.005)
		var model:Node3D=client.view.actors[0]
		var animator:AnimationPlayer=model.get_meta("clips")
		var skeleton:Skeleton3D=model.get_meta("weapon_skeleton")
		var leg:=skeleton.find_bone("thigh_l")
		moved=leg>=0 and model.get_meta("pose","")=="walk_loop" and animator.is_playing()
		if moved:
			var start_time:=animator.current_animation_position
			var start_pose:=skeleton.get_bone_pose_rotation(leg)
			moved=await see_pose(client,func(_s):return (model.get_meta("pose","")=="walk_loop" and
				absf(animator.current_animation_position-start_time)>.05 and
				skeleton.get_bone_pose_rotation(leg).angle_to(start_pose)>.05))
	key_event(KEY_D,false)
	if not moved:return false
	mouse_event(MOUSE_BUTTON_RIGHT,true)
	var guarding:bool=await see_pose(client,func(s):return s.stance==3)
	mouse_event(MOUSE_BUTTON_RIGHT,false)
	if not guarding or not await see_pose(client,func(s):return s.stance==0):return false
	mouse_event(MOUSE_BUTTON_LEFT,true)
	mouse_event(MOUSE_BUTTON_LEFT,false)
	if not await see_pose(client,func(s):return s.attack.stage in [2,3,4]):return false
	if not await see_pose(client,func(s):return s.attack.stage==0):return false
	mouse_event(MOUSE_BUTTON_LEFT,true)
	var charged:bool=await see_pose(client,func(s):return s.attack.stage==6)
	mouse_event(MOUSE_BUTTON_LEFT,false)
	if not charged or not await see_pose(client,func(s):return s.attack.stage in [2,3,4]):return false
	if not await see_pose(client,func(s):return s.attack.stage==0):return false
	key_event(KEY_ALT,true)
	key_event(KEY_ALT,false)
	if not await see_pose(client,func(s):return s.stance==4):return false
	return await see_pose(client,func(s):return s.stance==0)

func run()->void:
	var client=load("res://lan/client.tscn").instantiate()
	root.add_child(client)
	client.bindings.current=client.bindings.defaults.duplicate(true)
	client.menu.character_name.text=OS.get_environment("LAN_CHARACTER")
	if not client.load_identity():
		quit(1)
		return
	client.join_server("127.0.0.1",int(OS.get_environment("LAN_PORT")),OS.get_environment("LAN_CODE"))
	var until:=Time.get_ticks_msec()+30000
	var next_jump:=0
	var airborne:=false
	var checked_camera:=false
	while Time.get_ticks_msec()<until:
		await process_frame
		if client.deadline==0:
			push_error("联机测试连接失败："+client.menu.status.text)
			quit(1)
			return
		if client.latest.is_empty() or client.latest.players.size()<2:continue
		if not checked_camera:
			if not check_inventory(client):
				push_error("联机个人属性栏或背包快捷键未生效")
				quit(1)
				return
			if not check_camera(client):
				push_error("联机光标、鼠标捕获或视角输入未生效")
				quit(1)
				return
			checked_camera=true
			if client.latest.seat==2 and not await guest_controls(client):
				push_error("访客的镜头相对移动、攻击、格挡或翻滚未在权威快照中生效")
				quit(1)
				return
		var guest:bool=client.latest.seat==2
		if guest and Time.get_ticks_msec()>=next_jump:
			next_jump=Time.get_ticks_msec()+1800
			key_event(KEY_SPACE,true)
			await create_timer(.12).timeout
			key_event(KEY_SPACE,false)
		var index:int=0 if guest else client.view.actors.size()-1
		var model:Node3D=client.view.actors[index]
		var guest_id:int=client.latest["self"] if guest else client.frame.state.actors.back().id
		var fighter:Dictionary=client.frame.state.combat_actors[guest_id]
		var foot:Vector3=fighter.world_origin
		if fighter.height>.1 and model.global_position.distance_to(foot)<.12:
			airborne=true
		if airborne and fighter.height==0 and model.global_position.distance_to(foot)<.12 and not client.markers.is_empty():
			var terrain=client.view.terrain
			var up:=foot.normalized()
			var support:float=terrain.home_surface_radius(up)
			if support==0:
				var x:=floori(fposmod(atan2(up.z,up.x),TAU)*(terrain.width-1)/TAU)
				var y:=floori(acos(clampf(up.y,-1,1))*(terrain.rows-1)/PI)
				var hit=terrain.ground_contact(terrain.shore_vertices,up,x,y)
				if hit==null:continue
				support=Vector3(hit).length()
			if absf(foot.length()-support)>.08:continue
			print("LAN_OK ",int(client.latest.seat)," ground_error_m=",absf(foot.length()-support))
			await create_timer(1.5).timeout
			quit(0)
			return
	push_error("双人场景中未观察到移动、起跳和落地："+client.menu.status.text)
	quit(1)
