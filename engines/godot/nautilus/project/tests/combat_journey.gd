extends "res://tests/journey.gd"

class CombatClient extends "res://lan/client.gd":
	var results:Array=[]

	# 一次绘制可能收到多份可靠帧，保留每步已经验证过的动作回执。
	func receive(packet:Dictionary)->bool:
		var previous:=int(latest.get("tick",-1))
		if not super.receive(packet):return false
		if int(latest.tick)>previous:
			results.append_array(frame.timeline.confirmed_actions)
		return true

func make_client():
	return CombatClient.new()

func mouse(button:MouseButton,pressed:bool)->void:
	var event:=InputEventMouseButton.new()
	event.position=root.get_visible_rect().get_center()
	event.button_index=button
	event.pressed=pressed
	root.push_input(event,true)

func strike()->void:
	mouse(MOUSE_BUTTON_LEFT,true)
	mouse(MOUSE_BUTTON_LEFT,false)

func roll()->void:
	for pressed in [true,false]:
		var event:=InputEventKey.new()
		event.physical_keycode=KEY_ALT
		event.pressed=pressed
		root.push_input(event,true)

func confirmed(command:int,decision:int,step:int=0)->bool:
	for row in client.results:
		if row.command==command and row.decision==decision and row.phase==step and row.actor==int(client.latest.self):
			return true
	return false

func recovered()->bool:
	var timeline=client.frame.timeline
	if timeline.failed or timeline.confirmed_tick!=int(client.latest.tick):return false
	if timeline.pending.any(func(event):return event.get("discrete",false)):return false
	var actual:Dictionary=client.frame.combat_cache[int(client.latest.self)]
	var predicted:Dictionary=timeline.prediction_state.combat
	return actual.stance==0 and actual.attack.stage==0 and not actual.attack.buffered and actual.dodge_phase<0 \
		and predicted.stance==0 and predicted.stage==0 and not predicted.buffered and predicted.dodge_phase<0 \
		and not client.player_hud.combat_status.visible

func play()->bool:
	phase="确认新角色的攻击和防御能力"
	if int(client.latest.scene_kind)!=0 or client.primary_binding.kind!=1 or client.secondary_binding.kind!=2:return false
	var hud=client.player_hud
	var state:Dictionary=client.frame.state
	phase="短按主手，确认第一击"
	strike()
	if not await until(func():return state.attack.stage in [2,3,4] and state.attack.combo_step==1):return false
	if not confirmed(22,0) or not confirmed(23,0) or not hud.combat_status.text.contains("第 1 段"):return false
	var first:=int(state.attack.serial)
	client.results.clear()
	phase="第一击期间再次短按，确认后续攻击排队"
	strike()
	if not await until(func():return state.attack.buffered and hud.combat_status.text.contains("已排队")):return false
	phase="检查第二击的提交回执与动作序号"
	if not await until(func():return state.attack.combo_step==2 and state.attack.stage in [2,3,4]):return false
	if not confirmed(3,0,1) or state.attack.serial==first or not hud.combat_status.text.contains("第 2 段"):return false
	if not await until(recovered):return false
	phase="按住副手进入防御"
	mouse(MOUSE_BUTTON_RIGHT,true)
	if not await until(func():return state.stance==3 and hud.combat_status.text=="防御中"):return false
	phase="防御时翻滚被拒绝，预测仍保持防御"
	roll()
	if not await until(func():return confirmed(18,1) and hud.feedback.visible and hud.feedback.text.contains("翻滚未能开始")):return false
	if state.stance!=3 or client.frame.timeline.prediction_state.combat.stance!=3:return false
	mouse(MOUSE_BUTTON_RIGHT,false)
	if not await until(recovered):return false
	phase="解除防御后翻滚，确认扣除体力"
	var stamina:=float(state.attributes.stamina)
	roll()
	if not await until(func():return confirmed(18,0) and state.stance==4 and state.dodge_phase>=0):return false
	if state.attributes.stamina>=stamina or hud.combat_status.text!="翻滚中":return false
	phase="翻滚结束，确认权威与预测均回到待机"
	return await until(recovered)
