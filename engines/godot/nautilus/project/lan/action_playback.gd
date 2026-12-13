extends RefCounted
# 表现层只采样已确认远端姿态或本机 C++ 模拟帧，不处理动作许可、蓄力、取消、装备提交。
var samples:Dictionary={}

func record(id:int,fighter:Dictionary,tick:int,now:float)->void:
	var old:Dictionary=samples.get(id,{})
	if not old.is_empty() and tick<=int(old.tick):return
	old.erase("previous")
	samples[id]={"tick":tick,"time":now,"fighter":fighter.duplicate(true),"previous":old}

func remote_frame(sample:Dictionary,current:Dictionary,render_tick:float)->Dictionary:
	if sample.is_empty():return current.duplicate(true)
	var previous:Dictionary=sample.previous
	var f:Dictionary=sample.fighter.duplicate(true)
	if previous.is_empty() or render_tick>=float(sample.tick):return f
	var before:Dictionary=previous.fighter
	var t:=clampf((render_tick-float(previous.tick))/maxf(1.,float(sample.tick)-float(previous.tick)),0.,1.)
	# 实例或阶段变化只在相应服务端采样时刻生效；同一实例可插值纯动画进度。
	f=before.duplicate(true)
	var next:Dictionary=sample.fighter
	if f.attack.serial==next.attack.serial and f.attack.combo_step==next.attack.combo_step and f.attack.animation==next.attack.animation and f.attack.stage==next.attack.stage:
		for key in ["pose_phase","attack_charge_phase","jump_charge_phase"]:
			f.attack[key]=lerpf(float(f.attack[key]),float(next.attack[key]),t)
	if f.stance==next.stance and f.dodge_phase>=0 and next.dodge_phase>=f.dodge_phase:
		f.dodge_phase=lerpf(float(f.dodge_phase),float(next.dodge_phase),t)
	if f.switch_animation==next.switch_animation and f.quickbar.phase>=0 and next.quickbar.phase>=f.quickbar.phase:
		f.quickbar.phase=lerpf(float(f.quickbar.phase),float(next.quickbar.phase),t)
	return f

func draw(frame,_dt:float,now:float,motion_tracks:Dictionary={})->Dictionary:
	var state:Dictionary=frame.state
	if state.actors.is_empty():return state
	var rendered:=state.duplicate()
	rendered.combat_actors={}
	var local:Dictionary=state.actors[0]
	for id in state.combat_actors:
		var current:Dictionary=state.combat_actors[id]
		var f:Dictionary
		if id==local.id:
			frame.timeline.advance_to(now)
			var native:Dictionary=frame.timeline.prediction_state
			f=current.duplicate(true) if native.is_empty() else frame.combat(native.combat)
			# 预测只替换表现，库存、真实体力、生命与物品实例仍取权威帧。
			var bar:Dictionary=current.quickbar.duplicate(true)
			bar.phase=f.quickbar.phase
			bar.held_info=f.quickbar.held_info
			f.quickbar=bar
			f.walk_direction=current.get("walk_direction",0)
			rendered.attack=f.attack
			rendered.stance=f.stance
			rendered.height=f.height
			rendered.dodge_phase=f.dodge_phase
			rendered.bow_aim=f.bow_aim
		else:
			var sample:Dictionary=samples.get(id,{})
			var track=frame.remote_tracks.get(id)
			var realtime=motion_tracks.get(id)
			if realtime!=null and realtime.samples.size()>=2 and now-realtime.last_arrival<=.25:track=realtime
			var tick:=float(sample.get("tick",0))
			if track!=null and track.playback>=0:tick=track.playback/frame.timeline.step_s
			f=remote_frame(sample,current,tick)
		f.world_origin=current.world_origin
		rendered.combat_actors[id]=f
	return rendered
