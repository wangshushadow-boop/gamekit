extends "res://tests/journey.gd"

func play()->bool:
	if not await city():return false
	var space:=0
	for route in routes:
		if int(route.scene_kind)==1:
			space=int(route.instance_id)
			break
	if not space:return false
	var epoch:=int(client.latest.epoch)
	if role=="owner":
		if not await choose([100]) or not await choose([101]):return false
		if not await choose([105,space]):return false
	elif role=="guest":
		if not await choose([102]):return false
	else:return false
	phase="核对整队抵达太空"
	if not await until(func():
		return int(client.latest.instance_id)==space and int(client.latest.epoch)==epoch+1 and not option([104]).is_empty()
	):return false
	# 队员离队后发起好友申请，队长收到申请后才解散，避免双方抢先退出。
	if role=="guest":
		if not option([105]).is_empty() or not await choose([104]):return false
		if not await choose([110]):return false
		return await until(func():return not option([113]).is_empty() and not option([100]).is_empty())
	if not await choose([111]) or not await choose([104]):return false
	return await until(func():return not option([113]).is_empty() and not option([100]).is_empty())
