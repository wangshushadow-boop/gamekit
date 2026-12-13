extends "res://tests/journey.gd"

func berries()->int:
	var count:=0
	for item in client.frame.inventory(client.latest).items:
		if item.definition=="nautilus_berry":count+=int(item.quantity)
	return count

func settled()->bool:
	for row in panel.rows:
		if row.group=="市场" and "已结清" in row.title and "已付 6 · 冻结 0" in row.detail:return true
	return false

func sell(balance:int)->bool:
	# 排班消耗口粮，发电后把仓库到灵田的配送运力留给第二批。
	for plan in [[430,2,0],[430,3,2],[430,4,4],[430,7,6],[470],[471],[472,4],[473]]:
		if not await choose(plan):return false
	var stock:=berries()
	if not await until(func():return not option([541]).is_empty()):return false
	var order:=int(option([541]).args[1])
	if not option([541]).confirm or not await choose([541,order,2]):return false
	phase="首批交割后核对到账和扣货，等待买方离开"
	if not await until(func():
		return int(client.latest.gold)==balance+3 and berries()==stock-1 and int(client.latest.online_count)==2 and option([541]).is_empty() and not option([542,order]).is_empty()
	):return false
	if not option([542,order]).confirm or not await choose([542,order]):return false
	phase="签收后核对卖方结清，不能再发货、签收或领件"
	if not await until(func():return settled() and int(client.latest.gold)==balance+6):return false
	return berries()==stock-2 and option([542]).is_empty() and option([543]).is_empty() and option([544]).is_empty()

func buy(owner:int,balance:int,stock:int)->bool:
	phase="三人会合后向星主定向求购浆果"
	var request:=[540,owner,0]
	if not await until(func():return int(client.latest.online_count)==3 and not option(request).is_empty()):return false
	if not option(request).confirm or not await choose(request):return false
	if int(client.latest.gold)!=balance-6 or not option([541]).is_empty() or not option([542]).is_empty():return false
	phase="第一批当面入包，剩余三枚金币继续冻结"
	if not await until(func():
		for row in panel.rows:
			if row.group=="市场" and "已付 3 · 冻结 3" in row.detail and berries()==stock+1:return true
		return false
	):return false
	# 地表帧携带本人背包，前往另一颗公共星逐件核对邮件领取前后的库存。
	var destination:=0
	for route in routes:
		if int(route.scene_kind)==0 and int(route.planet_id)!=int(client.latest.planet_id):
			destination=int(route.instance_id)
			break
	if not option([544]).is_empty() or not destination or not await travel("0 %d"%destination):return false
	phase="异地签收只生成附件，领取前背包保持原状"
	if not await until(func():return settled() and not option([544]).is_empty()):return false
	if berries()!=stock+1 or not option([543]).is_empty() or not await choose([544]):return false
	phase="核对领件后余额和背包，附件不能重复领取"
	if not await until(func():return option([544]).is_empty() and berries()==stock+2):return false
	return int(client.latest.gold)==balance-6

func carry(balance:int,stock:int)->bool:
	phase="等待卖方托运，承运人不能替双方交割或领件"
	if not await until(func():return not option([543]).is_empty(),30000):return false
	if not option([541]).is_empty() or not option([542]).is_empty() or not option([544]).is_empty():return false
	if not option([543]).confirm or not await choose([543]):return false
	phase="签收不改变承运人余额与背包，不能重复签收"
	if not await until(func():return option([543]).is_empty()):return false
	return not settled() and option([544]).is_empty() and int(client.latest.gold)==balance and berries()==stock

func play()->bool:
	var balance:=int(client.latest.gold)
	var owner:=int(client.menu.star_map.planets[int(client.latest.planet_id)].owner_id)
	if role=="owner":return await sell(balance)
	if role=="guest":return await buy(owner,balance,berries())
	if role=="carrier":return await carry(balance,berries())
	return false
