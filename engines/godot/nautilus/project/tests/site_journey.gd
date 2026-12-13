extends "res://tests/journey.gd"

func quantity(definition:String)->int:
	var count:=0
	for item in client.frame.inventory(client.latest).items:
		if item.definition==definition:count+=int(item.quantity)
	return count

func terrain_matches(lake:float,peak:float)->bool:
	var terrain:Dictionary=client.frame.terrain
	if terrain.is_empty():return false
	var w:=int(terrain.width)
	return (absf(terrain.heights[4*w+2]-lake)<0.006 and terrain.surfaces[4*w+2]==1
		and absf(terrain.heights[6*w]-peak)<0.006)

func cabin()->int:
	for row in client.frame.state.sites:
		if int(row[1])==2 and int(row[2])==130 and int(row[3])==0 and int(row[4])==1:
			var id:=int(row[0])
			if not client.view.surface.sites.has(id):continue
			var model:Node3D=client.view.surface.sites[id]
			var anchor:Vector3=client.frame.terrain.directions[int(row[2])-1]
			if model.is_inside_tree() and model.position.normalized().dot(anchor)>0.99999:return id
	return 0

func play()->bool:
	var planet:=int(client.latest.planet_id)
	var before:Dictionary=client.frame.terrain
	var lake:=float(before.heights[4*before.width+2])-3.0
	var peak:=float(before.heights[6*before.width])+9.0
	var stone:=quantity("nautilus_stone")
	var wood:=quantity("nautilus_wood")
	if not await asset("J","11") or quantity("nautilus_stone")!=stone+1:return false
	phase="核对挖库堆山的材料抵扣和下游风险"
	var earth:=option([431])
	if earth.is_empty() or not earth.confirm or "石料 ×3" not in earth.detail or "下游" not in earth.detail:return false
	var old:=option([430,2,0])
	if old.is_empty() or not await choose([431]):return false
	if earth.plot.cells!=[25,26,40] or int(earth.plot.region)!=130:return false
	phase="核对水库、山峰与过期选址"
	if not await until(func():return terrain_matches(lake,peak) and option(old.args).is_empty()):return false
	if quantity("nautilus_stone")!=stone-2:return false
	var plan:=option([430,2,0])
	if plan.is_empty() or not plan.confirm or "木材 ×2" not in plan.detail or "石料 ×1" not in plan.detail:return false
	if plan.plot.cells!=[0] or int(plan.plot.entrance)!=1:return false
	if not await choose(plan.args):return false
	phase="核对小屋模型、占地与扣料"
	if not await until(func():return cabin()>0 and option([430,2,0]).is_empty()):return false
	var id:=cabin()
	if quantity("nautilus_stone")!=stone-3 or quantity("nautilus_wood")!=wood-2:return false
	if not await city() or not await choose([1,planet]):return false
	phase="重访地块，核对地表和同一座小屋"
	return await until(func():return terrain_matches(lake,peak) and cabin()==id and option([430,2,0]).is_empty())
