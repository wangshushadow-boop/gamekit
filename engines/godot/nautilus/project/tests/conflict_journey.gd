extends "res://tests/journey.gd"

class ConflictClient extends "res://lan/client.gd":
	var rival:=0
	var next_attack:=0
	var hit:=false
	var build_facing:=Vector3.ZERO

	func receive(packet:Dictionary)->bool:
		if not super.receive(packet):return false
		for impact in frame.pending_feedback.impacts:
			if impact.attacker_id==int(latest.self) and impact.target_id==rival and impact.damage>0:
				hit=true
		return true

	# 仅代替键鼠输入。角色移动、锁定和伤害确认均经过正式客户端。
	func flush_controls()->void:
		if build_facing!=Vector3.ZERO:
			send_motion(Vector3.ZERO,build_facing,0,0)
			return
		if not rival:
			super.flush_controls()
			return
		var actors:Array=frame.state.actors
		var up:Vector3=actors[0].p
		for i in range(1,actors.size()):
			if actors[i].id!=rival:continue
			var target:Vector3=actors[i].p
			var distance:=up.angle_to(target)*float(frame.state.radius)
			var facing:=target.slide(up).normalized()
			if distance<0.05:facing=actors[0].f
			var movement:=facing if distance>1.3 else -facing if distance<0.6 else Vector3.ZERO
			send_motion(movement,facing,0,0)
			if distance<2.5 and int(latest.tick)>=next_attack:
				view.lock_id=rival
				view.lock_target=i
				send_motion(movement,facing,0,3)
				next_attack=int(latest.tick)+15
			return
		send_motion(Vector3.ZERO,actors[0].f,0,0)

var store:=0
var stack:=0

func make_client():
	return ConflictClient.new()

func status_row(group:String,title:String)->Dictionary:
	for row in panel.rows:
		if row.group==group and row.title==title:return row
	return {}

func safety(home:int)->bool:
	if role=="guest":
		phase="访客核对星主声明和操作权限"
		if not await until(func():
			var row:=status_row("安全声明","星球 %d"%home)
			return not row.is_empty() and "安全声明生效中" in row.detail
		):return false
		if not option([750]).is_empty() or not option([751]).is_empty():return false
		return await asset("O","1 0 0")
	if not await choose([750,home]):return false
	phase="访客看到声明后前往公共星"
	if not await until(func():return not option([751,home]).is_empty() and int(client.latest.online_count)==1):return false
	if not await choose([751,home]):return false
	return await until(func():return not option([750,home]).is_empty() and option([751,home]).is_empty())

func build_asset(kind:String,args:String)->int:
	phase=kind+" "+args
	var serial:=int(client.latest.asset_seq)+1
	client.menu.asset_requested.emit(kind,args)
	if client.assets.pending!=serial or not await until(func():return client.assets.pending==0):return -1
	if int(client.latest.asset_reply_serial)!=serial or int(client.latest.asset_seq)!=serial:return -1
	return int(client.latest.asset_reply_result)

func warehouse()->bool:
	if await build_asset("C","3")!=24:return false
	# 仓库落在角色前方 2.5 米。只在位置受阻时转向，等服务端确认朝向再用原套件试下一处。
	client.menu.close_menu()
	var actor:Dictionary=client.frame.state.actors[0]
	var forward:Vector3=actor.f
	var up:Vector3=actor.p
	for i in 8:
		client.build_facing=forward.rotated(up.normalized(),i*TAU/8)
		if not await until(func():
			var actual:Vector3=client.frame.vec(client.frame.actor_cache[int(client.latest.self)][2])
			return actual.dot(client.build_facing)>0.999
		):return false
		var result:=await build_asset("B","3 1")
		if result==27:break
		if result!=26:return false
	client.build_facing=Vector3.ZERO
	for row in client.latest.facilities:
		if int(row.kind)==3 and int(row.scope)==1:store=int(row.id)
	if not store:return false
	for item in client.latest.items:
		if item[1]!="nautilus_berry":continue
		if not await asset("F","%d 1 %d 3"%[store,item[0]]):return false
		for row in client.latest.facilities:
			if int(row.id)==store and row.items.size()==1:stack=int(row.items[0][0])
		return stack>0
	return false

func battle(number:int,attack:bool,home:int)->bool:
	var title:="第 %d 轮 · "%number
	if attack:
		phase="等待复活和当轮双方阵营"
		if not await until(func():
			var row:=option([752])
			return not row.is_empty() and int(row.args[5])==number and "公会" in row.title+row.detail
		):return false
		if not await choose([752]):return false
	phase=title+"确认同场开战"
	if not await until(func():return not status_row("据点争夺",title+"争夺中").is_empty()):return false
	if not option([752]).is_empty() or not option([750]).is_empty():return false
	client.menu.close_menu()
	if attack:
		for entity in client.latest.players:
			if int(entity)!=int(client.latest.self):client.rival=int(entity)
		if not client.rival:return false
	phase=title+"核对实际击败与控制权"
	var winner:="个人 %d"%home if number==1 else "公会 "
	if not await until(func():
		for row in panel.rows:
			if row.group=="据点争夺" and row.title.begins_with(title+"控制方 · "+winner):
				return "击败玩家" in row.detail and (not attack or client.hit)
		return false
	,25000):return false
	client.rival=0
	return true

func play()->bool:
	var home:=int(client.latest.planet_id)
	var owner:=int(client.menu.star_map.planets[home].owner_id)
	if (role=="owner")!=(owner==int(client.latest.player_id)):return false
	if not await until(func():return int(client.latest.online_count)==2,30000):return false
	if not await safety(home):return false
	var mine:=0
	var instance:=0
	for route in routes:
		if int(route.scene_kind)==0 and client.menu.star_map.planets[int(route.planet_id)].public_access:
			mine=int(route.planet_id)
			instance=int(route.instance_id)
			break
	if not instance or not await travel("0 %d"%instance):return false
	if role=="owner":
		if not await warehouse():return false
	else:
		# 星主撤销声明会更新全局产权版本，等双方会合后的新版建造报价。
		phase="等待星主建仓并刷新地块许可"
		if not await until(func():return client.latest.buildings.size()==1 and not option([752]).is_empty()):return false
		if not await choose([430,2,0]):return false
	if not await until(func():return client.latest.players.size()==2 and client.frame.state.sites.size()==1):return false
	if not await battle(1,role=="owner",owner) or not await battle(2,role=="guest",owner):return false
	phase="两轮争夺后公共星仍无主，私人仓库授权及库存不变"
	if int(client.menu.star_map.planets[mine].owner_id) or int(client.menu.star_map.planets[home].owner_id)!=owner:return false
	if client.latest.buildings.size()!=1 or client.frame.state.sites.size()!=1:return false
	if role=="guest":
		for row in client.latest.facilities:
			if row.actions.withdraw or row.has("items"):return false
		return true
	if not await until(func():return float(client.latest.attributes.health)>0):return false
	for row in client.latest.facilities:
		if int(row.id)!=store or int(row.owner)!=owner or not row.actions.withdraw:continue
		if row.items.size()!=1 or int(row.items[0][0])!=stack or int(row.items[0][3])!=3:return false
		return await asset("F","%d 2 %d 1"%[store,stack])
	return false
