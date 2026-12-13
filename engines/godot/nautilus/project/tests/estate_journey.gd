extends "res://tests/journey.gd"

func purchased(home:int,owner:int)->int:
	for planet in client.menu.star_map.planets.values():
		if int(planet.id)!=home and int(planet.owner_id)==owner and not planet.home and not planet.public_access:
			return int(planet.id)
	return 0

func denied(planet:int)->bool:
	phase="核对未授权的星图旅行被拒绝"
	var epoch:=int(client.latest.epoch)
	var instance:=int(client.latest.instance_id)
	client.menu.travel_requested.emit("%d 0"%planet)
	var command:=int(client.assets.travel_command)
	if not command or not await until(func():return not client.assets.travel_command):return false
	return int(client.latest.reliable_ack)>=command and int(client.latest.result)==8 and int(client.latest.epoch)==epoch and int(client.latest.instance_id)==instance

func owner_trip(home:int,owner:int,balance:int)->bool:
	for i in 4:
		if not await asset("J","6"):return false
	if int(client.latest.gold)!=balance+12 or not await city():return false
	phase="在产权中心核对无主星报价"
	if not await until(func():return not option([402,home]).is_empty()):return false
	var quote:=option([400])
	if quote.is_empty() or not quote.confirm:return false
	var planet:=int(quote.args[1])
	var price:=int(quote.args[2])+(int(quote.args[3])<<32)
	var candidate:Dictionary=client.menu.star_map.planets[planet]
	if price!=10 or int(candidate.owner_id) or candidate.public_access:return false
	if not await choose(quote.args):return false
	phase="原地刷新星图并保留首颗家园"
	if not await until(func():return purchased(home,owner)==planet and option([400]).is_empty()):return false
	if not client.menu.star_map.planets[home].home or option([401,home]).is_empty():return false
	# 访客先尝试直接登陆，收到拒绝回执后才会申请好友。
	if not await choose([111]) or not await choose([402,planet]):return false
	if not await until(func():return not option([403,planet]).is_empty()):return false
	if not await choose([401,planet]):return false
	phase="核对扣款和访客抵达"
	if int(client.latest.gold)!=balance+12-price or int(client.latest.planet_id)!=planet:return false
	if not await until(func():return int(client.latest.online_count)==2):return false
	# 解除好友关系后访客返回主城，星主仍应能对异地访客收回权限。
	if not await choose([113]):return false
	if not await until(func():return int(client.latest.online_count)==1):return false
	if not await choose([403,planet]) or not await choose([1,home]):return false
	return int(client.latest.planet_id)==home and int(client.latest.gold)==balance+12-price

func guest_trip(home:int,owner:int,balance:int)->bool:
	if not await city():return false
	phase="旁观者在主城收到产权变更"
	if not await until(func():return purchased(home,owner)!=0):return false
	var planet:=purchased(home,owner)
	if not await until(func():return option([400,planet]).is_empty()):return false
	if not option([401,planet]).is_empty() or not await denied(planet):return false
	if not await choose([110,owner]) or not await choose([401,planet]):return false
	if int(client.latest.planet_id)!=planet or int(client.latest.gold)!=balance:return false
	if not option([402,planet]).is_empty() or not option([403,planet]).is_empty():return false
	phase="与星主会合后离开"
	if not await until(func():return not option([110,owner]).is_empty()):return false
	if not await city():return false
	phase="收回登陆权限后不可重入"
	if not await until(func():return option([401,planet]).is_empty()):return false
	return await denied(planet)

func play()->bool:
	var home:=int(client.latest.planet_id)
	var owner:=int(client.menu.star_map.planets[home].owner_id)
	var balance:=int(client.latest.gold)
	if role=="owner" and owner==int(client.latest.player_id):return await owner_trip(home,owner,balance)
	if role=="guest" and owner!=int(client.latest.player_id):return await guest_trip(home,owner,balance)
	return false
