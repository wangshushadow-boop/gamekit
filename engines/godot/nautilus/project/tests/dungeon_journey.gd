extends "res://tests/journey.gd"

func berries()->int:
	var count:=0
	for item in client.frame.inventory(client.latest).items:
		if item.definition=="nautilus_berry":count+=int(item.quantity)
	return count

func key(code:Key,pressed:bool)->void:
	var event:=InputEventKey.new()
	event.physical_keycode=code
	event.pressed=pressed
	root.push_input(event,true)

func position_on_server()->Vector3:
	return client.local_space.targets[int(client.latest.self)]

func objective(seal:bool)->Dictionary:
	for row in panel.rows:
		if row.group!="副本":continue
		if seal and row.title=="前往封印核心":return row
		if not seal and row.title in ["前往左机关","前往右机关"]:return row
	return {}

func activate(seal:bool)->bool:
	phase="等待封印" if seal else "等待机关"
	if not await until(func():return not objective(seal).is_empty()):return false
	var row:=objective(seal)
	if not row.args.is_empty() or not option([321]).is_empty() or not option([322]).is_empty():return false
	# 跟随菜单中的实际目标，机关位置随实例、队伍和代次变化。
	if not row.has("waypoint") or not client.local_space.waypoint.visible:return false
	var goal:Vector3=client.frame.vec(row.waypoint)
	if not goal.is_equal_approx(client.local_space.waypoint.position):return false
	phase=row.title+" "+str(goal)
	client.menu.close_menu()
	var delta:=goal-position_on_server()
	if delta.length()<=1:return false
	var code:=KEY_W if seal else (KEY_A if delta.x<0 else KEY_D)
	key(code,true)
	var near:=await until(func():return position_on_server().distance_to(goal)<.75)
	key(code,false)
	if not near:return false
	if not await until(func():return not option([321]).is_empty() and client.frame.vec(client.latest.cartesian_movement).is_zero_approx()):return false
	if position_on_server().distance_to(goal)>1:return false
	return await choose([321,client.latest.instance_id])

func play()->bool:
	var home:=int(client.latest.planet_id)
	var before:=berries()
	var room:=0
	for route in routes:
		if int(route.scene_kind)==3:
			room=int(route.instance_id)
			break
	if not room or not await city():return false
	var epoch:=int(client.latest.epoch)
	if role=="owner":
		if not await choose([100]) or not await choose([101]):return false
		phase="等待两人入队后锁定名单"
		if not await until(func():return not option([105,room]).is_empty()):return false
		if not await choose([320,room]):return false
		if not await until(func():return option([320,room]).is_empty()):return false
		if not await choose([105,room]):return false
	elif role=="guest":
		if not await choose([102]) or not option([320]).is_empty():return false
	else:return false
	phase="核对整队抵达委托实例"
	if not await until(func():
		return int(client.latest.instance_id)==room and int(client.latest.epoch)==epoch+1 and int(client.latest.online_count)==2
	):return false
	if not await activate(role=="owner"):return false
	phase="等待个人领奖资格"
	if not await until(func():return not option([322,room]).is_empty()):return false
	# 队员先回地表，队长应能独立领取自己的奖励。
	if role=="owner" and not await until(func():return int(client.latest.online_count)==1):return false
	if not await choose([322,room]):return false
	if not await until(func():return option([322]).is_empty()):return false
	# 组队与通关都不授予队长私星的登陆权。队员前往公共星核对个人奖励。
	if role=="guest":
		home=0
		for route in routes:
			if int(route.scene_kind)==0 and client.menu.star_map.planets[int(route.planet_id)].public_access:
				home=int(route.planet_id)
				break
	if not home or not await travel("%d 0"%home):return false
	phase="核对个人奖励只增加一枚浆果"
	return int(client.latest.planet_id)==home and berries()==before+1
