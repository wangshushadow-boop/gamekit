extends "res://tests/journey.gd"

func coordinates(planet:int)->Vector3i:
	var row:Dictionary=client.menu.star_map.planets[planet]
	return Vector3i(row.x,row.y,row.z)

func fuel()->int:
	var count:=0
	for item in client.frame.inventory(client.latest).items:
		if item.definition=="nautilus_wood":count+=int(item.quantity)
	return count

# 以新流水重交保护生效前的真实选项，检查服务端拒绝回执。
func denied(args:Array)->bool:
	var values:=PackedStringArray()
	for value in args:values.append(str(int(value)))
	var serial:=int(client.latest.asset_seq)+1
	client.menu.asset_requested.emit("D"," ".join(values))
	if client.assets.pending!=serial or not await until(func():return client.assets.pending==0):return false
	return int(client.latest.asset_reply_serial)==serial and int(client.latest.asset_reply_result)==7 and int(client.latest.asset_seq)==serial

func play()->bool:
	var home:=int(client.latest.planet_id)
	var owner:=int(client.latest.player_id)
	var chart=client.menu.star_map
	if not chart.planets[home].home or int(chart.planets[home].owner_id)!=owner:return false
	var original:=coordinates(home)
	for action in [[430,7,0],[430,6,48],[471]]:
		if not await choose(action):return false
	var wood:=fuel()
	if not await choose([478]) or fuel()!=wood-1:return false
	phase="核对迁移能耗与黑洞阻挡"
	if not await until(func():return not option([700,1]).is_empty()):return false
	var move:=option([700,1])
	if not move.confirm or int(move.args[4])!=1 or not option([700,2]).is_empty():return false
	if not await choose(move.args) or not await choose([702]):return false
	phase="暂停时不可推进，星图保留起点"
	if not await until(func():return not option([703]).is_empty()):return false
	if not option([707]).is_empty() or coordinates(home)!=original:return false
	if not await choose([703]) or not await choose([707]):return false
	phase="迁移后刷新家园坐标"
	var moved:=original+Vector3i(1000,0,0)
	if not await until(func():return coordinates(home)==moved):return false
	var gold:=int(client.latest.gold)
	if not await city():return false
	if not await until(func():return not option([400]).is_empty()):return false
	var quote:=option([400])
	var target:=int(quote.args[1])
	var price:=int(quote.args[2])+(int(quote.args[3])<<32)
	var destination:=coordinates(target)
	var stars:int=chart.planets.size()
	if not await choose(quote.args) or int(client.latest.gold)!=gold-price:return false
	if not await until(func():return int(chart.planets[target].owner_id)==owner):return false
	if not await choose([1,home]) or int(client.latest.planet_id)!=home:return false
	phase="核对撞击安置清单与安全声明"
	if not await until(func():return not option([701,target]).is_empty()):return false
	var merge:=option([701,target])
	if not merge.confirm or not merge.detail.contains("安置清单") or int(merge.args[4])<=0:return false
	if not await choose([750,home]) or not await denied(merge.args):return false
	if not option([701,target]).is_empty() or coordinates(home)!=moved:return false
	if not await choose([751,home]) or not await choose([701,target]):return false
	phase="迁移已核销上一期配额，撞击需再次供能"
	if not await until(func():return not option([702]).is_empty() and not option([478]).is_empty()):return false
	if not option([707]).is_empty() or not await choose([478]) or fuel()!=wood-2:return false
	phase="核对撞击本期能耗"
	if not await until(func():return not option([707]).is_empty()):return false
	var advance:=option([707])
	if not advance.confirm or int(advance.args[4])!=int(merge.args[4]):return false
	if not await choose([750,target]) or not await denied(advance.args):return false
	if not option([707]).is_empty() or not chart.planets.has(target) or coordinates(home)!=moved:return false
	if not await choose([751,target]) or not await choose([707]):return false
	phase="合并只结算一次，保留家园产权和发动机"
	if not await until(func():return not chart.planets.has(target) and coordinates(home)==destination):return false
	if chart.planets.size()!=stars-1 or not chart.planets[home].home or int(chart.planets[home].owner_id)!=owner:return false
	if not await denied(advance.args) or not option([401,target]).is_empty() or not option([707]).is_empty():return false
	if fuel()!=wood-2 or int(client.latest.gold)!=gold-price or option([700]).is_empty():return false
	if not await city() or not await choose([1,home]):return false
	return int(client.latest.planet_id)==home and coordinates(home)==destination
