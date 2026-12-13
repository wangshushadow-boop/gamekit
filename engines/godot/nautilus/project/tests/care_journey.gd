extends "res://tests/journey.gd"

func quantity(definition:String)->int:
	var count:=0
	for item in client.frame.inventory(client.latest).items:
		if item.definition==definition:count+=int(item.quantity)
	return count

func detail(title:String)->String:
	for row in panel.rows:
		if row.title.begins_with(title):return row.detail
	return ""

func owner_trip(marker:String)->bool:
	var before:Dictionary=client.latest
	var planet:=int(before.planet_id)
	var seeds:=quantity("nautilus_seed")
	var herbs:=quantity("nautilus_spirit_herb")
	if not await choose([402,planet]):return false
	if not option([600]).is_empty() or not await choose([404,planet]):return false
	for plan in [[430,2,0],[430,3,2],[430,4,4],[430,7,6],[470],[471],[472,4],[473],[474,4]]:
		if not await choose(plan):return false
	if quantity("nautilus_seed")!=seeds-1 or not await choose([600,planet]):return false
	# 代管人先核对星主在线时没有结算入口，再通过好友申请通知星主。
	if not await choose([111]):return false
	phase="星主断线，等待代管人收到结算回执"
	client.stop("离线代管",true)
	var deadline:=Time.get_ticks_msec()+85000
	while not FileAccess.file_exists(marker) and Time.get_ticks_msec()<deadline:
		await process_frame
	if not FileAccess.file_exists(marker) or not client.reconnect_button.is_visible_in_tree():return false
	client.reconnect_button.pressed.emit()
	phase="重连原世界并核对交接报告"
	if not await until(func():return not client.latest.is_empty() and not option([476,4]).is_empty()):return false
	for key in ["world_id","player_id","planet_id","instance_id"]:
		if before[key]!=client.latest[key]:return false
	var report:=detail("上次离线报告")
	for text in ["消耗电力 1","运力 1","交接时待领 1 单","代管 · 完工 1 单","排产已扣 浆果种子 ×1","产出 灵草 ×2"]:
		if not report.contains(text):return false
	if report.contains("重连补算") or not option([475]).is_empty():return false
	if quantity("nautilus_spirit_herb")!=herbs or quantity("nautilus_seed")!=seeds-1:return false
	if not await choose([601,planet]) or not await choose([476,4]):return false
	phase="解除委托后保留访客授权，成品仅交付一次"
	if not await until(func():return option([476]).is_empty() and not option([600,planet]).is_empty()):return false
	return quantity("nautilus_spirit_herb")==herbs+2 and quantity("nautilus_seed")==seeds-1

func guest_trip(marker:String)->bool:
	var seeds:=quantity("nautilus_seed")
	var herbs:=quantity("nautilus_spirit_herb")
	phase="星主在线时不可代管"
	if not await until(func():return detail("受托生产").contains("星主在线"),30000):return false
	if not option([602]).is_empty() or not await choose([110]):return false
	phase="等待星主离线和灵田整班完工"
	if not await until(func():return not option([602]).is_empty(),80000):return false
	if not detail("受托生产").contains("星主离线") or not await choose([602]):return false
	phase="代管人不可重复结算、排产或领取"
	if not await until(func():return option([602]).is_empty()):return false
	for code in [474,475,476,600,601]:
		if not option([code]).is_empty():return false
	if quantity("nautilus_seed")!=seeds or quantity("nautilus_spirit_herb")!=herbs:return false
	# 两个独立进程只同步回执到达，交接结果均从重连后的服务端帧读取。
	var done:=FileAccess.open(marker,FileAccess.WRITE)
	if not done:return false
	done.close()
	phase="星主解除委托后代管入口消失"
	return await until(func():return detail("受托生产").is_empty() and option([602]).is_empty(),20000)

func play()->bool:
	var marker:=OS.get_environment("LAN_READY").get_base_dir().path_join("care.done")
	if role=="owner":return await owner_trip(marker)
	if role=="guest":return await guest_trip(marker)
	return false
