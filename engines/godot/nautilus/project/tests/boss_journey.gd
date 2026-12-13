extends "res://tests/journey.gd"

class BossClient extends "res://lan/client.gd":
	var boss_id:=0
	var next_attack:=0
	var hit_boss:=false

	func receive(packet:Dictionary)->bool:
		if not super.receive(packet):return false
		for impact in frame.pending_feedback.impacts:
			if impact.attacker_id==int(latest.self) and impact.target_id==boss_id and impact.damage>0:
				hit_boss=true
		return true

	# 只替换键鼠取向，移动、锁定攻击和预测仍走正式客户端的发送路径。
	func flush_controls()->void:
		if not boss_id:
			super.flush_controls()
			return
		var actors:Array=frame.state.actors
		var up:Vector3=actors[0].p
		for i in range(1,actors.size()):
			if actors[i].id!=boss_id:continue
			var target:Vector3=actors[i].p
			var facing:=target.slide(up).normalized()
			var distance:=up.angle_to(target)*float(frame.state.radius)
			var movement:=facing if distance>1.3 else Vector3.ZERO
			send_motion(movement,facing,0,0)
			if distance<2.5 and int(latest.tick)>=next_attack:
				view.lock_id=boss_id
				view.lock_target=i
				send_motion(movement,facing,0,3)
				next_attack=int(latest.tick)+15
			return
		send_motion(Vector3.ZERO,actors[0].f,0,0)

func make_client():
	return BossClient.new()

func announcement(suffix:String)->bool:
	for row in panel.rows:
		if row.group=="公开首领" and row.title.ends_with(suffix):return true
	return false

func target_id()->int:
	for row in panel.rows:
		if row.group=="公开首领" and row.title.begins_with("首领 #"):
			return row.title.trim_prefix("首领 #").to_int()
	return 0

func play()->bool:
	if not await city():return false
	phase="等待公开首领进入挑战阶段"
	if not await until(func():return announcement("· 挑战"),90000):return false
	var destination:=option([350])
	if destination.is_empty() or not option([351]).is_empty():return false
	var instance:=int(destination.args[1])
	if not await choose([350,instance]):return false
	phase="两人抵达同一分线，核对派驻实体"
	if not await until(func():
		return int(client.latest.instance_id)==instance and client.latest.players.size()==2 and client.frame.actor_cache.has(target_id())
	):return false
	client.boss_id=target_id()
	phase="接近首领、锁定攻击，等待个人命中和击败结算"
	print(role," · 首领 #",client.boss_id," · 实例 ",instance)
	if not await until(func():return client.hit_boss and not option([351]).is_empty(),20000):return false
	client.boss_id=0
	var reward:=option([351])
	var points:=str(reward.detail).get_slice("我的贡献 ",1).get_slice(" ",0).to_int()
	var balance:=int(client.latest.gold)
	if points<=0 or not await choose([351]):return false
	phase="核对个人贡献对应金币、已领状态和重复领取入口"
	return await until(func():
		return int(client.latest.gold)==balance+points and option([351]).is_empty() and announcement("首领奖励已领取"))
