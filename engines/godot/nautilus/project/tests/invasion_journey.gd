extends "res://tests/journey.gd"

class PatrolClient extends "res://lan/client.gd":
	var rival:=0
	var hits:=0
	var next_attack:=0

	func receive(packet:Dictionary)->bool:
		if not super.receive(packet):return false
		for impact in frame.pending_feedback.impacts:
			if impact.attacker_id==int(latest.self) and impact.target_id==rival and impact.damage>0:
				hits+=1
		return true

	# 只代替玩家的移动与攻击输入，接近到近战距离后锁定收到的对手实体。
	func flush_controls()->void:
		if not rival:
			super.flush_controls()
			return
		var actors:Array=frame.state.actors
		var up:Vector3=actors[0].p
		for i in range(1,actors.size()):
			if actors[i].id!=rival or not actors[i].attackable:continue
			var target:Vector3=actors[i].p
			var facing:=target.slide(up).normalized()
			if facing.is_zero_approx():facing=actors[0].f
			var distance:=up.angle_to(target)*float(frame.state.radius)
			var move:=facing if distance>1.3 else (-facing if distance<0.6 else Vector3.ZERO)
			# 两次命中后退开，给追击的警员让出与星主之间的通路。
			if hits>=2:
				send_motion(-facing if distance<6.0 else Vector3.ZERO,facing,0,0)
				return
			send_motion(move,facing,0,0)
			if distance<2.5 and int(latest.tick)>=next_attack:
				view.lock_id=rival
				view.lock_target=i
				send_motion(move,facing,0,3)
				next_attack=int(latest.tick)+20
			return
		send_motion(Vector3.ZERO,actors[0].f,0,0)

func make_client():
	return PatrolClient.new()

func status(title:String)->String:
	for row in panel.rows:
		if row.group=="星球攻防" and row.title==title:return row.detail
	return ""

func denied(planet:int)->bool:
	phase="未经授权不能从星图进入私人星球"
	var epoch:=int(client.latest.epoch)
	client.menu.travel_requested.emit("%d 0"%planet)
	var command:=int(client.assets.travel_command)
	if not command or not await until(func():return not client.assets.travel_command):return false
	return int(client.latest.reliable_ack)>=command and int(client.latest.result)==8 and int(client.latest.epoch)==epoch

func play()->bool:
	var home:=int(client.latest.planet_id)
	var owner:=int(client.menu.star_map.planets[home].owner_id)
	var space:=0
	for route in routes:
		if int(route.scene_kind)==1:
			space=int(route.instance_id)
			break
	if not owner or not space or (role=="owner")!=(owner==int(client.latest.player_id)):return false
	if not await travel("0 %d"%space):return false
	if role=="guest" and not await denied(home):return false
	if not await choose([800]):return false
	# 第一轮撤离，新一轮须重新登记警情，不能复用已关闭的首报。
	if role=="guest":
		if not await choose([802,home,owner,1]) or not await choose([802,home,owner,2]):return false
	elif not await choose([804,home,1]):return false
	phase="核对第二次太空遭遇、首次报案与增援时刻"
	var orbit:="太空遭遇 · 警情 #2"
	if not await until(func():return "距增援" in status(orbit)):return false
	if int(client.latest.instance_id)!=space or not option([801]).is_empty():return false
	var report:=status(orbit).split("\n")[1]
	var first:=report.get_slice(" ",1).to_int()
	var arrival:=report.get_slice(" ",5).to_int()
	if arrival-first!=300:return false
	if not await choose([803,home,2]):return false
	phase="各自登陆后沿用原警情，核对地面交战关系"
	var ground:="地面战 · 警情 #2"
	if not await until(func():return int(client.latest.planet_id)==home and client.latest.players.size()==2 and report in status(ground)):return false
	if not option([804]).is_empty():return false
	var other:=0
	for id in client.latest.players:
		if int(id)!=int(client.latest.self):other=int(id)
	if not await until(func():return client.markers.has(other) and client.markers[other].text=="敌方玩家"):return false
	if role=="guest":
		phase="锁定星主，两次命中不推迟增援"
		client.rival=other
		if not await until(func():return client.hits>=2):return false
		if report not in status(ground):return false
	phase="核对两名警员按原定期限出警"
	if not await until(func():return "增援已到 · 在场警员 2 人" in status(ground),20000):return false
	# 报警、增援按世界步计时。地面实例休眠时本地步数会落后。
	var dispatch:=status(ground).split("世界步 ")
	if dispatch.size()!=2 or dispatch[1].to_int()<arrival or report not in status(ground):return false
	phase="警员击败进攻者，守方获胜并结案"
	if not await until(func():return "警情 #2 已结案" in status("守方获胜 · 星球 %d"%home),35000):return false
	if not await until(func():return other not in client.latest.players or (client.markers.has(other) and client.markers[other].text=="玩家")):return false
	return int(client.menu.star_map.planets[home].owner_id)==owner and status(ground).is_empty()
