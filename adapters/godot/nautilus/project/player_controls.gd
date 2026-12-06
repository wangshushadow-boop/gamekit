extends Node3D
# 两种客户端共用按键状态、动作队列和球面切向输入，提交由各自的会话负责。
const WorldView=preload("res://world_view.gd")
const InputBindings=preload("res://input/bindings.gd")
const Gestures=preload("res://input_gestures.gd")
# 键位只产生输入意图；长短按、双击识别不进入 C++ 业务。
const COMMANDS={"interact":1,"plant":2}
const DIRECTIONS=["walk_forward","walk_back","move_left","move_right"]
const MOTION=["sprint","crouch","secondary_action"]
var view=WorldView.new()
var bindings=InputBindings.new()
var gestures=Gestures.new()
var pending:Array[int]=[]
var evade_direction:=Vector3.ZERO
var primary_binding:Dictionary={}
var secondary_binding:Dictionary={}
var aim_action:String=""
func load_gameplay_input()->bool:
	if not bindings.load_defaults("res://input/defaults.yaml") or not gestures.load_config("res://input_behavior.yaml"):
		return false
	view.lock_range_m=gestures.lock_range_m
	view.camera_look_up_deg=gestures.camera_look_up_deg
	return true

func press_gameplay(action:String,key:String,repeated:bool,allow_hand_action:bool,placing:bool=false)->bool:
	if action=="lock_on":
		if not repeated and view.distance<60:view.toggle_lock()
		return true
	if action in DIRECTIONS:
		if not repeated and not bindings.held.has(key):
			var was_held:bool=bindings.pressed(action)
			bindings.down(key)
			if not was_held:
				if not placing and action!="walk_forward" and gestures.direction_pressed(action,Time.get_ticks_msec()) and view.distance<60 and not bindings.pressed("dodge"):
					queue_evade(21,direction_for(action))
				# 翻滚键先于方向键、且尚未提交固定步时，补全本次翻滚方向。
				if bindings.pressed("dodge") and 18 in pending and evade_direction==Vector3.ZERO:
					evade_direction=movement_direction()
		return true
	if action=="dodge":
		if not repeated and not bindings.held.has(key) and view.distance<60:
			bindings.down(key)
			queue_evade(18,movement_direction())
		return true
	if action in ["primary_action","secondary_action"]:
		if not repeated:
			var was_held:bool=bindings.pressed(action)
			bindings.down(key)
			var binding:Dictionary=primary_binding if action=="primary_action" else secondary_binding
			if not was_held and view.distance<60 and allow_hand_action:
				if int(binding.get("kind",0))==1:
					if bool(binding.get("info",{}).get("projectile",false)) and aim_action!="" and not bindings.pressed(aim_action):return true
					if gestures.attack_pressed(key,action=="secondary_action"):pending.append(30 if action=="secondary_action" else 22)
				elif int(binding.get("kind",0))==3:view.set_bow_aim(true)
		return true
	if action=="jump":
		# 地面松键起跳，空中再按触发第二跳；多个绑定共享同一次按压。
		if not repeated and not bindings.held.has(key) and view.distance<60:
			if not bindings.pressed("jump"):pending.append(28)
			bindings.down(key)
		return true
	if action in MOTION:
		if not repeated:
			bindings.down(key)
		return true
	if COMMANDS.has(action):
		if not repeated:pending.append(COMMANDS[action])
		return true
	return false

func queue_evade(action:int,direction:Vector3)->void:
	# 同一固定步最多发送一个闪避方向，取消未释放的蓄力和本帧攻击意图。
	if 18 in pending or 21 in pending:return
	gestures.cancel_attack()
	for command in [3,20,22,23,29,30,31,32]:
		while command in pending:pending.erase(command)
	evade_direction=direction
	pending.append(action)

func release_gameplay_key(key:String,enabled:bool)->bool:
	var cancel_prepare:=false
	var action:String=bindings.held.get(key,"")
	bindings.up(key)
	if action==aim_action and aim_action!="" and not bindings.pressed(action):
		view.set_bow_aim(false)
		if gestures.attack_key!="":
			gestures.cancel_attack()
			pending.erase(22);pending.erase(30)
			cancel_prepare=true
	if action=="jump" and not bindings.pressed("jump") and enabled and view.distance<60:
		pending.append(4)
	if key==gestures.attack_key:
		var attack:int=gestures.attack_released(key)
		if attack>0 and enabled and view.distance<60:
			pending.append(attack)
	return cancel_prepare

func direction_for(action:String)->Vector3:
	var forward:Vector3=view.camera_forward()
	var right:=forward.cross(view.up_before)
	match action:
		"walk_forward":return forward.normalized()
		"walk_back":return -forward.normalized()
		"move_left":return -right.normalized()
		"move_right":return right.normalized()
	return Vector3.ZERO

func aim_ray()->Array[Vector3]:
	if view.lock_target>=0:
		var origin:Vector3=view.actors[0].global_position+view.up_before*1.3
		return [origin,origin.direction_to(view.lock_marker.global_position)]
	var center:=get_viewport().get_visible_rect().get_center()
	return [view.camera.project_ray_origin(center),view.camera.project_ray_normal(center)]

func update_reticle(reticle,attack:Dictionary)->void:
	reticle.update_aim(view.bow_aim,attack)
	reticle.position=Vector2.ZERO
	if view.bow_aim and view.lock_target>=0:
		var point:Vector3=view.lock_marker.global_position
		if view.camera.is_position_in_frustum(point):
			reticle.position=view.camera.unproject_position(point)-reticle.size*.5
		else:reticle.hide()

func movement_direction() -> Vector3:
	var forward:Vector3=view.camera_forward()
	var right:=forward.cross(view.up_before)
	var x:=int(bindings.pressed("move_right"))-int(bindings.pressed("move_left"))
	var z:=int(bindings.pressed("walk_forward"))-int(bindings.pressed("walk_back"))
	return (right*x+forward*z).normalized()

func motion_flags(movement:Vector3)->int:
	var sprint:bool=bindings.pressed("sprint") and movement!=Vector3.ZERO and not view.bow_aim
	return int(sprint) | (int(bindings.pressed("crouch"))<<1) | (int(bindings.pressed("secondary_action"))<<2) | (int(bindings.pressed("primary_action"))<<5) | (int(view.bow_aim)<<4) | (int(bindings.pressed("jump"))<<3)

func facing_direction(movement:Vector3,flags:int)->Vector3:
	if view.bow_aim and view.lock_target<0:return (-view.camera.global_basis.z).slide(view.up_before).normalized()
	return view.lock_facing() if view.lock_target>=0 and not (flags&1) else movement

func update_hand_bindings(state:Dictionary,allow_aim:bool)->void:
	primary_binding=state.get("primary_binding",{})
	secondary_binding=state.get("secondary_binding",{})
	aim_action="primary_action" if int(primary_binding.get("kind",0))==3 else ("secondary_action" if int(secondary_binding.get("kind",0))==3 else "")
	var guard_held:bool=(int(primary_binding.get("kind",0))==2 and bindings.pressed("primary_action")) or (int(secondary_binding.get("kind",0))==2 and bindings.pressed("secondary_action"))
	if aim_action=="" or guard_held or state.dodge_phase>=0 or state.quickbar.phase>=0:
		view.set_bow_aim(false)
	elif allow_aim and view.distance<60:
		view.set_bow_aim(bindings.pressed(aim_action))
