extends "res://tests/journey.gd"

func quantity(definition:String)->int:
	var count:=0
	for item in client.frame.inventory(client.latest).items:
		if item.definition==definition:count+=int(item.quantity)
	return count

func play()->bool:
	var balance:=int(client.latest.gold)
	var seeds:=quantity("nautilus_seed")
	var wood:=quantity("nautilus_wood")
	if not await city():return false
	phase="主城场所与赌场公示"
	for venue in range(1,11):
		if option([270,venue]).is_empty():return false
	var casino:=option([270,9])
	var fee:=int(casino.args[2])
	if fee<=0 or not casino.confirm or "无金币奖励" not in casino.detail:return false
	if not await choose([270,2]) or not await choose([270,9]):return false
	phase="核对掷骰结果"
	if not await until(func():return "已收 %d 金币"%fee in option([270,9]).get("detail","")):return false
	var result:String=option([270,9]).detail
	if "已收集 1/6" not in result or panel.wallet.text.strip_edges()!="%d 金币"%(balance-fee):return false
	if not await choose([271]) or not await choose([1]):return false
	if client.latest.gold!=balance-fee:return false
	if not await asset("J","10") or not await choose([274]):return false
	if quantity("nautilus_seed")!=seeds+1 or quantity("nautilus_wood")!=wood+1:return false

	if not await city():return false
	phase="核对上一局和本日接取限制"
	if option([270,9]).detail!=result or not option([271]).is_empty():return false
	if not await choose([272]) or not await choose([1]):return false
	if not await asset("J","11") or not await choose([273]):return false
	if quantity("nautilus_wood")!=wood:return false
	if not await choose([274]):return false
	phase="交样与领奖只结算一次"
	if not await until(func():return option([274]).is_empty() and option([273]).is_empty()):return false
	return quantity("nautilus_seed")==seeds+3 and client.latest.gold==balance-fee
