extends RefCounted
# 同一套模型和动作配置分别驱动可见角色与独立采样骨架。
const Models = preload("res://models.gd")
const CombatFeedback = preload("res://combat_feedback.gd")
const WeaponSweep = preload("res://weapon_sweep.gd")
const JumpPreparation = preload("res://jump_preparation.gd")
const WeaponChange=preload("res://weapon_change.gd")
const BowFootwork=preload("res://bow_footwork.gd")
const ActionPose=preload("res://action_pose.gd")
const BowVisual=preload("res://bow_visual.gd")
const PlanetSurface = preload("res://planet_surface.gd")

var surface: PlanetSurface
var art: Models
var feedback: CombatFeedback
var weapon_sweep: WeaponSweep

func _init(ground: PlanetSurface, effects: CombatFeedback, sweep: WeaponSweep) -> void:
	surface = ground
	art = ground.art
	feedback = effects
	weapon_sweep = sweep

func make_combat_visuals(actor:Node3D,p:Vector3,movement_visual:Dictionary)->Dictionary:
	var result:Dictionary={"previous":p,"id":0,"bow":BowVisual.new(),"aim_pose":null,"change":null,"feet":null,"jump":null,"trail":WeaponSweep.new()}
	var skeleton:Skeleton3D=actor.get_meta("weapon_skeleton",null) as Skeleton3D
	var animator:AnimationPlayer=actor.get_meta("clips",null) as AnimationPlayer
	if skeleton==null:return result
	var aim_pose:=ActionPose.new()
	aim_pose.actor=actor
	skeleton.add_child(aim_pose)
	result.aim_pose=aim_pose
	var change:=WeaponChange.new()
	if change.configure(skeleton,animator):
		skeleton.add_child(change)
		result.change=change
	else:change.free()
	if animator!=null:
		var feet:=BowFootwork.new()
		feet.configure(skeleton,animator)
		skeleton.add_child(feet)
		result.feet=feet
		if not movement_visual.is_empty():
			var jump:=JumpPreparation.new()
			if jump.configure(skeleton,animator,movement_visual):
				skeleton.add_child(jump)
				result.jump=jump
			else:jump.free()
	return result

# 所有同型人形共享同步隐藏采样器。每次按权威世界原点、朝向与相位重新取样，
# 不从可见骨架、相机、帧率、LOD 或上一次攻击者的姿态推断命中。
func sample_combat_pose(sweep_actor:Node3D,q:Dictionary)->PackedVector3Array:
	if not is_instance_valid(sweep_actor) or int(q.kind)!=0:return PackedVector3Array()
	var origin:Vector3=q.origin
	var up:=origin.normalized()
	var front:Vector3=Vector3(q.forward).slide(up).normalized()
	if front.length_squared()<.5:return PackedVector3Array()
	sweep_actor.global_transform=Transform3D(Basis(front.cross(up).normalized(),up,-front),origin)
	if int(q.gear)==0xffffffff:
		art.set_equipment(sweep_actor,[])
		if not art.animate(sweep_actor,[str(q.animation)],false,float(q.phase)):return PackedVector3Array()
		ActionPose.apply_offset(sweep_actor,q.action_direction,int(q.socket))
		var skeleton:Skeleton3D=sweep_actor.get_meta("weapon_skeleton")
		var hands:Array=sweep_actor.get_meta("attack_hands")
		if hands[0]<0 or hands[1]<0:return PackedVector3Array()
		var wrist:=skeleton.to_global(skeleton.get_bone_global_pose(hands[0]).origin)
		if int(q.socket)==1:
			wrist=wrist.lerp(skeleton.to_global(skeleton.get_bone_global_pose(hands[1]).origin),0.5)
		var basis:=sweep_actor.global_basis
		return PackedVector3Array([wrist,basis.x,basis.y,basis.z])
	art.set_equipment(sweep_actor,[str(q.visual)])
	var found:bool=false
	for part in sweep_actor.get_meta("gear_parts",[]):
		if part[0]!=str(q.visual) or not part[1].visible:continue
		found=(int(q.socket)==0 and part[1].get_parent()==sweep_actor.get_meta("weapon_mount",null)) or (int(q.socket)==1 and part[1].has_meta("off_hand_bone")) or (int(q.socket)==2 and part[2]=="bow" and part[1].has_meta("bow_bone"))
		if found:break
	if not found:return PackedVector3Array()
	if not art.animate(sweep_actor,[str(q.animation)],false,float(q.phase)):return PackedVector3Array()
	ActionPose.apply_offset(sweep_actor,q.action_direction,int(q.socket))
	var transform:Transform3D=weapon_sweep.socket_transform(sweep_actor,int(q.socket),str(q.visual))
	if absf(transform.basis.determinant())<.000001:return PackedVector3Array()
	if int(q.socket)==2 and not Vector3(q.action_direction).is_zero_approx():
		transform.basis=BowVisual.aim_basis(q.action_direction,up,front)
	if not str(q.blade).is_empty():weapon_sweep.record_pose(q,transform,feedback.config)
	return PackedVector3Array([transform.origin,transform.basis.x,transform.basis.y,transform.basis.z])

# 根据闪避请求的切向与角色自身朝向选择动画，不根据碰撞后的实际位移选择。
static func step_dodge_clip(direction:Vector3,forward:Vector3,up:Vector3)->String:
	var front:Vector3=forward.slide(up).normalized()
	var travel:Vector3=direction.slide(up).normalized()
	var right:Vector3=front.cross(up).normalized()
	var lateral:float=travel.dot(right)
	var longitudinal:float=travel.dot(front)
	if absf(lateral)>absf(longitudinal):
		return "dodge_right" if lateral>0 else "dodge_left"
	return "dodge_backward" if longitudinal<0 else "dodge_forward"

func draw_combat_actor(actor:Node3D,actor_id:int,p:Vector3,f:Vector3,facing:Vector3,state:Dictionary,visual:Dictionary,dt:float,radius:float,aiming:bool,movement_visual:Dictionary)->void:
	if int(visual.id)!=actor_id:
		visual.id=actor_id;visual.previous=p;visual.trail.reset()
	var prior:Vector3=visual.previous
	var moving:bool=prior.distance_squared_to(p)>1e-10
	var reversing:bool=(p-prior).dot(f)<0
	if state.has("walk_direction"):
		moving=state.walk_direction!=0
		reversing=state.walk_direction<0
	var up:Vector3=p.normalized()
	var render_facing:Vector3=f if int(state.attack.stage)>0 or int(state.stance)==3 else facing
	var jump_modifier:JumpPreparation=visual.jump
	var feet_modifier:BowFootwork=visual.feet
	var change_modifier:WeaponChange=visual.change
	var bow_modifier=visual.bow
	if state.stance==4:
		# 临时朝翻滚方向播放，末段平滑回到原逻辑朝向；摄像机和业务朝向均不改变。
		var direction:Vector3=Vector3(state.attack.get("evade_direction",Vector3.ZERO)).slide(up).normalized()
		if direction.length_squared()>.5:
			var roll_phase:float=float(state.dodge_phase)
			var turn_in:float=float(movement_visual.get("roll_turn_in_phase",.15))
			var turn_out:float=float(movement_visual.get("roll_turn_out_phase",.65))
			var weight:float=smoothstep(0.0,turn_in,roll_phase)*(1.0-smoothstep(turn_out,1.0,roll_phase))
			render_facing=facing.rotated(up,facing.signed_angle_to(direction,up)*weight)
	surface.pose(actor,p,render_facing,state.height)
	actor.global_position=Vector3(state.world_origin) # 与隐藏采样器一致的地面原点
	var clips:Array=["idle_loop"]
	var phase:float=-1.0
	if state.stance==4:
		clips=["roll"]
		phase=state.dodge_phase
	elif state.stance==5:
		# 四向专用原地动画，逻辑朝向保持不变。碰撞阻挡也不改变动画方向。
		var evade:Vector3=state.attack.get("evade_direction",Vector3.ZERO)
		clips=[step_dodge_clip(evade,Vector3(f),up)]
		phase=state.dodge_phase
	elif bool(state.attack.projectile) and int(state.attack.stage) in [5,6]:
		clips=[str(state.attack.animation)]
		phase=float(state.attack.pose_phase)
	elif bool(state.attack.projectile) and int(state.attack.stage) in [2,3,4]:
		clips=[str(state.attack.animation)]
		phase=float(state.attack.pose_phase)
	elif aiming:
		clips=[str(state.aim_animation)]
	elif int(state.attack.stage)==1:
		# 自动接敌时只使用行走/待机动作，不预摆挥剑姿势。
		clips=["walk_loop"] if moving else ["idle_loop"]
	elif int(state.attack.stage) in [5,6]:
		# 使用实际攻击动画的前摇部分逐步准备，释放从同一采样进度继续。
		clips=feedback.attack_clips(state.attack)
		phase=float(state.attack.pose_phase)
	elif int(state.attack.stage) in [2,3,4]:
		clips=feedback.attack_clips(state.attack)
		# 前摇结束对应配置的动画接触帧，而非所有武器强制使用同一归一化进度。
		phase=float(state.attack.pose_phase) # 实际战斗阶段不被表现顿帧覆盖
	elif feedback.reaction(actor_id)>0 and state.stance!=3:
		clips=["hit_chest"] # 若模型没有此动作，仍有程序化倾斜反馈
		phase=1.0-feedback.reaction(actor_id)
	elif state.height>0: clips=["jump_loop"]
	elif state.stance==3:
		clips=[str(state.guard_animation)]
		phase=float(state.guard_phase) # 可见盾牌与碰撞姿态一致
	elif state.stance==2: clips=["crouch_fwd_loop"] if moving else ["crouch_idle_loop"]
	elif moving: clips=["sprint_loop"] if state.stance==1 else ["walk_loop"]
	var backwards:bool=clips[0] in ["walk_loop","crouch_fwd_loop"] and reversing
	# 闪避取消必须即时显示，旧受击顿帧不能覆盖新动作。
	if state.dodge_phase<0 and int(state.attack.stage)==0 and int(state.stance)!=3 and feedback.is_frozen(actor_id) and not feedback.is_outgoing_frozen(actor_id):
		feedback.pause_animation(actor)
	else:
		if not art.animate(actor,clips,phase<0,phase,backwards) and (int(state.attack.stage)>=2 or state.stance in [3,5] or aiming):
			push_error("可见动作动画缺失："+str(clips))
	var aim_direction:Vector3=state.action_direction
	if visual.aim_pose!=null:
		visual.aim_pose.direction=aim_direction
		visual.aim_pose.attack_socket=int(state.attack.socket) if int(state.attack.stage)>0 else -1
	# 保留行走/冲刺动画循环，仅叠加由蓄力进度驱动的准备姿态。
	if is_instance_valid(jump_modifier):
		var charge:float=float(state.attack.get("jump_charge_phase",0.0))
		var allowed:bool=state.height<=0 and int(state.attack.stage)==0 and int(state.stance) in [0,1] and feedback.reaction(actor_id)<=0
		jump_modifier.set_charge(charge if allowed else 0.0,moving,dt,not allowed)
	if is_instance_valid(feet_modifier):
		var stride:float=prior.distance_to(p)*radius
		if Vector3(p-prior).dot(f)<0:stride=-stride
		feet_modifier.advance_step(stride,moving and (aiming or (bool(state.attack.projectile) and int(state.attack.stage) in [2,3,4,5,6])))
	if is_instance_valid(change_modifier):change_modifier.set_phase(float(state.quickbar.phase),str(state.switch_animation))
	actor.scale.y=1.0
	art.set_equipment(actor,state.equipment_visuals)
	if (bool(state.get("primary_binding",{}).get("info",{}).get("projectile",false)) or bool(state.get("secondary_binding",{}).get("info",{}).get("projectile",false))) and actor.has_meta("bow_mount"):
		bow_modifier.configure(actor)
		var drawing:bool=bool(state.attack.projectile) and state.attack.stage in [5,6]
		bow_modifier.update(aim_direction if aiming or bool(state.attack.projectile) else Vector3.ZERO,up,f,state.attack.attack_charge_phase,drawing)
	# 人形受击动作不可用时，程序化轻微倾斜仍然可见。
	if state.dodge_phase<0 and int(state.attack.stage)==0 and state.stance!=3:feedback.apply_reaction(actor,actor_id)
	visual.previous=p
