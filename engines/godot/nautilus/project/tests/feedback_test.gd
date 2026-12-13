extends SceneTree

const Feedback=preload("res://combat_feedback.gd")

func hit(id:int,tick:int,flags:int=0,damage:float=3.)->Array:
	return [id,tick,9,7,[0.,1.,0.],[1.,0.,0.],[0.,8.,0.],damage,flags,2,0,0]

func packet(tick:int,hits:Array=[],actions:Array=[],dropped:int=0)->Dictionary:
	return {"tick":tick,"impacts":hits,"action_results":actions,"action_results_dropped":dropped}

func check_feedback()->bool:
	var frame=preload("res://network/frame.gd").new()
	frame.timeline.actor_id=7
	if not frame.record_feedback(packet(10)):return false
	# 同一步的请求与提交可以共用动作序号，服务端队列也可能把本人的新命中放到旧命中前面。
	var request:=[11,7,22,0,0,9,4]
	var commit:=[11,7,23,1,1,9,4]
	var first:=packet(12,[hit(4,12,129,0.),hit(3,11),hit(3,11)],[request,commit],2)
	if not frame.record_feedback(first) or not frame.record_feedback(first):return false
	if not frame.record_feedback(packet(14,[hit(4,13),hit(5,12),hit(6,14)],[commit,[14,7,21,0,0,0,5]])):return false
	var batch:Dictionary=frame.take_feedback()
	if batch.impacts.size()!=3 or batch.action_results.size()!=3 or batch.action_feedback_dropped!=2:return false
	if batch.impacts[0].event_id!=3 or batch.impacts[1].event_id!=4 or batch.impacts[2].event_id!=6:return false
	if batch.action_results[0].phase!=0 or batch.action_results[1].phase!=1 or batch.action_results[2].tick!=14:return false
	if Feedback.notice(batch,7).find("完美格挡")<0:return false
	if not frame.record_feedback(first) or not frame.take_feedback().impacts.is_empty():return false
	if frame.record_feedback(packet(16,[hit(7,17)])) or frame.record_feedback(packet(16,[[7]])):return false
	if frame.record_feedback(packet(16,[hit(7,15)],[[15,9,22,0,0,7,5]])):return false
	# 新实例的 tick 和事件号都可从头开始，尚未绘制的旧反馈不能跨场景。
	if not frame.record_feedback(packet(16,[hit(7,16)],[[16,7,21,1,0,0,6]])):return false
	frame.reset_feedback()
	if not frame.record_feedback(packet(2,[hit(1,2,1,1.5)])):return false
	batch=frame.take_feedback()
	if batch.impacts.size()!=1 or batch.impacts[0].event_id!=1 or not batch.action_results.is_empty():return false
	if Feedback.notice(batch,7).find("1.5")<0:return false
	if not frame.record_feedback(packet(4,[],[[4,7,22,1,0,0,0]])):return false
	if Feedback.notice(frame.take_feedback(),7)!="攻击未能开始":return false
	if not frame.record_feedback(packet(5,[],[[5,7,3,1,1,0,0]])):return false
	if Feedback.notice(frame.take_feedback(),7)!="攻击未能完成":return false
	if not frame.record_feedback(packet(6,[hit(2,6),hit(3,6,0,1.)])):return false
	batch=frame.take_feedback()
	if not Feedback.notice(batch,7).contains("4.0 点生命"):return false
	if not Feedback.notice(batch,9).contains("4.0 点伤害"):return false
	if not Feedback.notice(batch,8).is_empty():return false
	if not frame.record_feedback(packet(7,[],[[7,7,22,2,0,0,0]])):return false
	if not Feedback.notice(frame.take_feedback(),7).is_empty():return false
	if not frame.record_feedback(packet(8,[],[],1)):return false
	if not Feedback.notice(frame.take_feedback(),7).contains("未显示"):return false
	return Feedback.notice(frame.take_feedback(),7).is_empty()

func _initialize()->void:
	if not check_feedback():
		push_error("权威命中和动作反馈回归失败")
		quit(1)
		return
	print("Nautilus authoritative feedback OK")
	quit(0)
