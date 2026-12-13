extends "res://tests/journey.gd"

func quantity(definition:String)->int:
	var count:=0
	for item in client.frame.inventory(client.latest).items:
		if item.definition==definition:count+=int(item.quantity)
	return count

func discoveries()->String:
	for row in panel.rows:
		if row.title=="本星勘探记录":return row.detail
	return ""

func leg(destination:int)->bool:
	var epoch:=int(client.latest.epoch)
	var prefix:=[203,destination]
	phase="等待两人登船和航费报价"
	if not await until(func():return "在船 2 人" in option(prefix).get("detail","")):return false
	if not option(prefix).confirm or not "支付 1 金币" in option(prefix).detail:return false
	if not await choose(prefix):return false
	return await until(func():
		return int(client.latest.epoch)==epoch+1 and int(client.latest.instance_id)==destination and not option([202]).is_empty())

func play()->bool:
	var home:=int(client.latest.planet_id)
	var gold:=int(client.latest.gold)
	var wood:=quantity("nautilus_wood")
	var stone:=quantity("nautilus_stone")
	var seeds:=quantity("nautilus_seed")
	var space:=0
	var station:=0
	var surface:=0
	for route in routes:
		match int(route.scene_kind):
			0:
				if not surface and int(route.planet_id)!=home:surface=int(route.instance_id)
			1:
				if not space:space=int(route.instance_id)
			2:
				if not station and not route.city:station=int(route.instance_id)
	if not space or not station or not surface or not await city():return false
	var port:=int(client.latest.instance_id)
	var epoch:=int(client.latest.epoch)
	if role=="owner":
		if not await choose([200]) or not await leg(space) or not await leg(station):return false
		if not await choose([202]) or not await choose([272]):return false
		if not await choose([200]) or not await leg(surface) or not await choose([202]):return false
		phase="公共星采石、采木与交样"
		if int(client.latest.gold)!=gold-3:return false
		if not await asset("J","11") or not await asset("J","10"):return false
		if not await until(func():return "木材" in discoveries() and "石料" in discoveries()):return false
		if not await choose([273]) or not await choose([274]):return false
		if quantity("nautilus_wood")!=wood or quantity("nautilus_stone")!=stone+1 or quantity("nautilus_seed")!=seeds+2:return false
		if not await choose([200]) or not await leg(space) or not await leg(port):return false
	elif role=="guest":
		if not await choose([201]):return false
		phase="乘员随船抵达公共星"
		if not await until(func():return int(client.latest.epoch)==epoch+3 and int(client.latest.instance_id)==surface and not discoveries().is_empty()):return false
		if not option([203]).is_empty() or int(client.latest.gold)!=gold or not "暂无记录" in discoveries():return false
		phase="随船返航主城"
		if not await until(func():return int(client.latest.epoch)==epoch+5 and int(client.latest.instance_id)==port):return false
	else:return false
	# 出生星属于首位角色。普通乘员下船后只能返回已获授权的地表。
	var destination:="%d 0"%home if role=="owner" else "0 %d"%surface
	if not await choose([202]) or not await travel(destination):return false
	phase="核对五段航费与乘员余额"
	return int(client.latest.gold)==gold-(5 if role=="owner" else 0)
