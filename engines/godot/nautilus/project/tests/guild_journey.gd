extends "res://tests/journey.gd"

func press(button:Button)->bool:
	phase=button.text
	if button.disabled or not button.is_visible_in_tree():return false
	var serial:=int(client.latest.asset_seq)+1
	button.pressed.emit()
	return await receipt(serial)

func play()->bool:
	var guild=client.menu.organization
	if not client.menu.guild_button.is_visible_in_tree():return false
	client.menu.guild_button.pressed.emit()
	if not guild.is_visible_in_tree():return false
	if role=="owner":
		guild.create.pressed.emit()
		if not await press(guild.confirm):return false
		if int(client.latest.organization.id)!=int(client.latest.player_id) or not guild.management.visible:return false
		phase="等待同场玩家"
		if not await until(func():return not guild.invite.disabled,30000):return false
		var target:=int(guild.selected_id(guild.candidates))
		if not target or not await press(guild.invite):return false
		phase="等待受邀玩家加入公会"
		if not await until(func():return guild.selected_id(guild.members)==target):return false
		for check in guild.permissions:check.button_pressed=true
		if not await press(guild.save):return false
		phase="等待成员确认离开公会"
		return await until(func():return client.latest.organization.members.is_empty())
	if role!="guest":return false
	phase="等待公会邀请"
	if not await until(func():return guild.accept.is_visible_in_tree()):return false
	var invitation:=int(client.latest.organization.invite)
	if not invitation or not await press(guild.accept):return false
	if int(client.latest.organization.id)!=invitation or int(client.latest.organization.invite):return false
	phase="核对资产权限和会长身份相互独立"
	if not await until(func():return int(client.latest.organization.rights)==127):return false
	if guild.management.visible or client.latest.organization.has("members") or client.latest.organization.has("candidates"):return false
	guild.leave.pressed.emit()
	if client.assets.pending or not await press(guild.confirm):return false
	return not int(client.latest.organization.id) and guild.create.is_visible_in_tree()
