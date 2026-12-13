extends "res://tests/journey.gd"

func quantity(definition:String)->int:
	var count:=0
	for item in client.frame.inventory(client.latest).items:
		if item.definition==definition:count+=int(item.quantity)
	return count

func research()->String:
	for row in panel.rows:
		if row.group=="科研工坊" and row.title.begins_with("材料研究 #"):return row.detail
	return ""

func contribute(action:String,item:String)->bool:
	var before:=quantity(item)
	if not option([633]).is_empty() or not await asset("J",action):return false
	phase="亲自采集后才可确认投入"
	if not await until(func():return not option([633]).is_empty()):return false
	var sample:=option([633])
	if not sample.confirm or quantity(item)!=before+1 or not await choose(sample.args):return false
	phase="只扣除本人一件样本并更新投入条件"
	return await until(func():return option(sample.args).is_empty() and quantity(item)==before and "（我） 贡献 1 点" in research())

func play()->bool:
	var home:=int(client.latest.planet_id)
	if not await city():return false
	if role=="owner":
		if not await choose([630]) or not await choose([631]):return false
		if not await until(func():return not option([632]).is_empty()):return false
		if not option([630]).is_empty() or not option([634]).is_empty():return false
		if not await choose([1,home]) or not await contribute("10","nautilus_wood"):return false
		phase="等待同伴投入石料"
		if not await until(func():return "已解锁 · 有使用权" in research()):return false
		if "木材 · 石料" not in research() or research().count("贡献 1 点")!=2:return false
		if not await city() or not await choose([634]):return false
		# 同伴确认获得使用权后发起好友申请，收到申请才收回许可。
		if not await choose([111]) or not await choose([635]):return false
		phase="许可收回后发起人保留成果"
		return await until(func():return option([635]).is_empty() and "已解锁 · 有使用权" in research())
	if role!="guest":return false
	phase="收到协作资格，等待发起人完成第一次投入"
	if not await until(func():return "进度 1/2" in research()):return false
	if not option([631]).is_empty() or not option([632]).is_empty():return false
	var surface:=0
	for route in routes:
		if int(route.scene_kind)==0 and int(route.planet_id)!=home:
			surface=int(route.instance_id)
			break
	if not surface or not await travel("0 %d"%surface):return false
	if not await contribute("11","nautilus_stone"):return false
	phase="协作者解锁成果后没有自动取得许可"
	if "已解锁 · 无使用权" not in research() or not option([633]).is_empty():return false
	if not await city():return false
	phase="核对使用权且不可转授"
	if not await until(func():return "已解锁 · 有使用权" in research()):return false
	if not option([634]).is_empty() or not option([635]).is_empty() or not await choose([110]):return false
	phase="许可收回后仍保留贡献"
	return await until(func():return "已解锁 · 无使用权" in research() and "（我） 贡献 1 点" in research())
