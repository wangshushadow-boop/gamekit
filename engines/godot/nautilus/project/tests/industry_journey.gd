extends "res://tests/journey.gd"

func quantity(definition:String)->int:
	var count:=0
	for item in client.frame.inventory(client.latest).items:
		if item.definition==definition:count+=int(item.quantity)
	return count

func play()->bool:
	var seeds:=quantity("nautilus_seed")
	var herbs:=quantity("nautilus_spirit_herb")
	if not await city() or not await choose([271]) or not await choose([1]):return false
	if not await asset("J","10") or not await choose([274]):return false
	if quantity("nautilus_seed")!=seeds+1:return false
	for plan in [[430,2,0],[430,3,2],[430,4,4],[430,7,6]]:
		if not await choose(plan):return false
	if not await choose([470]) or not await choose([471]):return false
	var food:=quantity("nautilus_berry")
	var fuel:=quantity("nautilus_wood")
	if not await choose([472,4]):return false
	phase="未通电时不可排产"
	if quantity("nautilus_berry")!=food-1 or not option([474]).is_empty():return false
	if not await choose([473]) or not await choose([474,4]):return false
	if quantity("nautilus_wood")!=fuel-1 or quantity("nautilus_seed")!=seeds:return false
	phase="等待灵田完成本班实际工时"
	if not option([475]).is_empty() or not option([476]).is_empty():return false
	if not await until(func():return not option([475,4]).is_empty(),80000):return false
	if not await choose([475,4]) or quantity("nautilus_spirit_herb")!=herbs:return false
	if not await choose([476,4]):return false
	phase="工单只交付一次"
	if not await until(func():return option([476]).is_empty() and option([475]).is_empty()):return false
	return quantity("nautilus_spirit_herb")==herbs+2 and quantity("nautilus_seed")==seeds
