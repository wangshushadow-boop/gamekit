extends Node3D
# 仅负责 Godot 战斗表现；不写入 C++ 权威位姿、生命值或全局时间。
var config:Dictionary={}
var reactions:Dictionary={}
var freezes:Dictionary={}
var outgoing_freezes:Dictionary={} # 每个攻击者独立锁定到接触帧
var dead:Dictionary={}
var effect_nodes:Array[Node3D]=[]
var effect_pool=preload("res://object_pool.gd").new()
var last_event_id:int=0
var shake_left:float=0.0
var shake_scale:float=1.0
var impact_sound:AudioStreamWAV
var block_sound:AudioStreamWAV

func _ready()->void:
	var lines:=PackedStringArray()
	for line in FileAccess.get_file_as_string("res://combat_feedback.yaml").split("\n"):
		if not line.strip_edges().begins_with("#"):lines.append(line)
	var data:Variant=JSON.parse_string("\n".join(lines))
	if not data is Dictionary:
		push_error("战斗表现配置缺失或格式非法")
		return
	config=data
	lines.clear()
	var geometry_path:String="res://data/templates/combat/geometry.yaml" if OS.has_feature("editor") else OS.get_executable_path().get_base_dir().path_join("data/templates/combat/geometry.yaml")
	for line in FileAccess.get_file_as_string(geometry_path).split("\n"):
		if not line.strip_edges().begins_with("#"):lines.append(line)
	var geometry:Variant=JSON.parse_string("\n".join(lines))
	if not geometry is Dictionary:
		push_error("公共战斗几何配置缺失");config.clear();return
	config["bodies"]=geometry.bodies
	config["clip_contact_phases"]=geometry.clip_contact_phases
	config["sweep_substeps"]=geometry.sweep_substeps
	for key in geometry.blades:config[key]=[geometry.blades[key].a,geometry.blades[key].b]
	config["blade_radius_m"]=geometry.blades.sword_blade.radius
	config["shield_guard_phase"]=geometry.shields.shield.phase
	config["shield_half_extents_m"]=geometry.shields.shield.half
	config["charge_proxy_radius_m"]=geometry.charge.radius
	config["charge_contact_height_m"]=geometry.charge.height
	config["guard_body_height_m"]=geometry.charge.guard_height
	config["rabbit_hurt_radius_m"]=geometry.bodies.rabbit.radius
	config["rabbit_hurt_height_m"]=geometry.bodies.rabbit.height
	config["beast_hurt_radius_m"]=geometry.bodies.beast.radius
	config["beast_hurt_height_m"]=geometry.bodies.beast.height
	if not config.has("clip_contact_phases") or not config.clip_contact_phases is Dictionary:
		push_error("缺少动作接触点配置");config.clear();return
	for key in config.clip_contact_phases:
		if float(config.clip_contact_phases[key])<=0 or float(config.clip_contact_phases[key])>=1:
			push_error("非法动画接触点："+key);config.clear();return
	for key in ["hit_stop_s","block_stop_s","heavy_stop_s","reaction_s","reaction_angle_rad","death_fall_s","camera_shake_s","camera_shake_m","camera_shake_hz","effect_range_m","max_effects_per_update","particle_count","particle_lifetime_s","particle_speed_mps"]:
		if not config.has(key) or float(config[key])<=0:
			push_error("非法战斗表现配置："+key);config.clear();return
	if not config.has("impact_volume_db"):
		push_error("缺少战斗音效音量");config.clear();return
	impact_sound=make_sound(false)
	block_sound=make_sound(true)

func reset()->void:
	# 星球切换、读档时事件编号可重置；清空旧角色与特效。
	reactions.clear()
	freezes.clear()
	outgoing_freezes.clear()
	dead.clear()
	last_event_id=0
	shake_left=0
	for node in effect_nodes:
		if is_instance_valid(node):node.queue_free()
	effect_nodes.clear()
	effect_pool.clear()

func advance(dt:float)->void:
	# 仅推进局部表现时钟，世界模拟保持 50Hz。
	for id in freezes.keys():
		freezes[id]=float(freezes[id])-dt
		if freezes[id]<=0:
			freezes.erase(id)
			outgoing_freezes.erase(id)
	for id in reactions.keys():
		if is_frozen(int(id)):continue
		var row:Dictionary=reactions[id]
		row.left=maxf(0.0,float(row.left)-dt)
		if row.left<=0:reactions.erase(id)
	for id in dead.keys():
		dead[id]=float(dead[id])+dt
		# 原地死亡姿态由快照 REST 保持；旧 ID 不无限累积。
		if dead[id]>float(config.get("death_fall_s",.35))+1.0:dead.erase(id)
	shake_left=maxf(0.0,shake_left-dt)
	for i in range(effect_nodes.size()-1,-1,-1):
		if not is_instance_valid(effect_nodes[i]):
			effect_nodes.remove_at(i)
			continue
		var node:Node3D=effect_nodes[i]
		if Time.get_ticks_usec()>=int(node.get_meta("expire_usec",0)):
			var particles:CPUParticles3D=node.get_child(0)
			var audio:AudioStreamPlayer3D=node.get_child(1)
			particles.emitting=false
			audio.stop()
			effect_pool.recycle(node)
			effect_nodes.remove_at(i)

func consume(events:Array,terrain:Node3D,player_p:Vector3,radius:float,player_id:int)->void:
	if config.is_empty():return
	var effects:int=0
	for event in events:
		var event_id:int=event.event_id
		if event_id<=last_event_id:continue
		last_event_id=event_id
		var flags:int=event.flags
		var player_hit:bool=int(event.attacker_id)==player_id or int(event.target_id)==player_id
		var near:bool=player_p.angle_to(Vector3(event.p))*radius<=float(config.effect_range_m)
		if not near and not player_hit:continue
		var blocked:bool=(flags&1)!=0
		var perfect:bool=(flags&128)!=0 # 完美格挡独立反馈
		var heavy:bool=(flags&86)!=0 # 暴击、致命、重击或反击
		var target:int=event.target_id
		var attacker:int=event.attacker_id
		var stop:float=float(config.heavy_stop_s if perfect else (config.block_stop_s if blocked else (config.heavy_stop_s if heavy else config.hit_stop_s)))
		if near or player_hit:
			# 只对当前攻击双方顿帧，不影响其他角色与世界模拟。
			freezes[attacker]=maxf(float(freezes.get(attacker,0.0)),stop)
			freezes[target]=maxf(float(freezes.get(target,0.0)),stop)
			outgoing_freezes[attacker]=true
		if player_hit:
			shake_left=float(config.camera_shake_s)
			shake_scale=1.2 if perfect else (1.5 if heavy else (.65 if blocked else 1.0))
		if float(event.damage)>0 or blocked:
			reactions[target]={"left":float(config.reaction_s),"direction":Vector3(event.direction),"strength":.45 if blocked else 1.0}
		if (flags&4)!=0:dead[target]=0.0
		if near and effects<int(config.max_effects_per_update):
			# 单位径向转为地形表面世界坐标；动物身体中部为估计接触点。
			var h:float=.35 if int(event.target_kind)==1 else .85
			var point:Vector3=terrain.surface_position(Vector3(event.p),h)
			if (flags&32)!=0:point=event.contact_world # 实际刀刃接触点优先
			spawn_impact(point,Vector3(event.direction),Vector3(event.p),blocked,perfect)
			effects+=1

func is_frozen(id:int)->bool:
	return freezes.has(id)

func is_outgoing_frozen(id:int)->bool:
	return is_frozen(id) and outgoing_freezes.has(id)

func reaction(id:int)->float:
	if not reactions.has(id):return 0.0
	return clampf(float(reactions[id].left)/float(config.reaction_s),0.0,1.0)

func death_progress(id:int)->float:
	if not dead.has(id):return 1.0
	return smoothstep(0.0,float(config.get("death_fall_s",.35)),float(dead[id]))

func attack_clips(attack:Dictionary)->Array:
	# 动画名称由 C++ 动作定义提供，不在表现层推导连击顺序。
	var name_text:String=str(attack.get("animation",""))
	return [] if name_text.is_empty() else [name_text]

func contact_phase(animation:String)->float:
	return float(config.get("clip_contact_phases",{}).get(animation,.48))

func attack_phase(attack:Dictionary)->float:
	var contact:float=contact_phase(str(attack.get("animation","")))
	var elapsed:float=float(attack.elapsed_s)
	var windup:float=float(attack.windup_s)
	var duration:float=float(attack.duration_s)
	if elapsed<=windup:return contact*clampf(elapsed/maxf(windup,.001),0.0,1.0)
	return lerpf(contact,1.0,clampf((elapsed-windup)/maxf(duration-windup,.001),0.0,1.0))

func pause_animation(actor:Node3D)->void:
	if actor.has_meta("clips"):
		var animator:AnimationPlayer=actor.get_meta("clips")
		animator.pause()

func apply_reaction(actor:Node3D,id:int)->void:
	var amount:float=reaction(id)
	if amount<=0:return
	var row:Dictionary=reactions[id]
	# 受力切向转换到角色局部空间；侧击与正面攻击产生不同倾斜方向。
	var local:Vector3=actor.basis.orthonormalized().inverse()*Vector3(row.direction)
	var axis:=Vector3(local.z,0,-local.x).normalized()
	if axis.length_squared()<.001:axis=Vector3.RIGHT
	var strength:float=float(config.reaction_angle_rad)*float(row.strength)*amount
	actor.rotate_object_local(axis,strength)

func camera_offset()->Vector2:
	if shake_left<=0 or config.is_empty():return Vector2.ZERO
	var duration:float=float(config.camera_shake_s)
	var age:float=duration-shake_left
	var envelope:float=pow(shake_left/duration,2)
	var wave:float=age*TAU*float(config.camera_shake_hz)
	return Vector2(sin(wave+1.2),cos(wave*1.31))*float(config.camera_shake_m)*envelope*shake_scale

func create_impact()->Node3D:
	var root:=Node3D.new()
	add_child(root)
	var particles:=CPUParticles3D.new()
	particles.emitting=false
	particles.one_shot=true
	particles.explosiveness=1.0
	particles.spread=65
	var mesh:=BoxMesh.new()
	mesh.size=Vector3(.035,.035,.09)
	var material:=StandardMaterial3D.new()
	material.shading_mode=BaseMaterial3D.SHADING_MODE_UNSHADED
	mesh.material=material
	particles.mesh=mesh
	root.add_child(particles)
	root.add_child(AudioStreamPlayer3D.new())
	return root

func spawn_impact(point:Vector3,direction:Vector3,up:Vector3,blocked:bool,perfect:bool=false)->void:
	# 复用节点、粒子网格和材质；每次重置全部变化参数及到期时间。
	var root:Node3D=effect_pool.acquire(create_impact)
	root.global_position=point
	effect_nodes.append(root)
	var particles:CPUParticles3D=root.get_child(0)
	var audio:AudioStreamPlayer3D=root.get_child(1)
	particles.emitting=false
	particles.amount=int(config.particle_count)
	particles.lifetime=float(config.particle_lifetime_s)
	particles.direction=(direction+up*.35).normalized()
	particles.gravity=-up*6.0
	particles.initial_velocity_min=float(config.particle_speed_mps)*.45
	particles.initial_velocity_max=float(config.particle_speed_mps)
	var particle_mesh:=particles.mesh as BoxMesh
	var material:=particle_mesh.material as StandardMaterial3D
	material.albedo_color=Color("#b9e9ff") if perfect else (Color("#ffe3a0") if blocked else Color("#ff9d42"))
	particles.restart()
	particles.emitting=true
	audio.stop()
	audio.stream=block_sound if blocked else impact_sound
	audio.volume_db=float(config.impact_volume_db)
	audio.max_distance=float(config.effect_range_m)
	audio.play()
	root.set_meta("expire_usec",Time.get_ticks_usec()+int((maxf(particles.lifetime,.15)+.1)*1000000.0))

func make_sound(blocked:bool)->AudioStreamWAV:
	# 22.05kHz 单声道 PCM：低频撞击 + 短噪声；格挡使用高频金属声。
	var rate:int=22050
	var count:int=int(rate*.12)
	var bytes:=PackedByteArray()
	bytes.resize(count*2)
	var rng:=RandomNumberGenerator.new()
	rng.seed=937 if blocked else 527
	for i in range(count):
		var t:float=float(i)/rate
		var tone:float=sin(TAU*(720.0 if blocked else 100.0)*t)
		var sample:float=(tone*.55+rng.randf_range(-1.0,1.0)*.45)*exp(-38.0*t)*minf(t*500.0,1.0)
		bytes.encode_s16(i*2,int(clampf(sample,-1,1)*28000))
	var stream:=AudioStreamWAV.new()
	stream.format=AudioStreamWAV.FORMAT_16_BITS
	stream.mix_rate=rate
	stream.stereo=false
	stream.data=bytes
	return stream
