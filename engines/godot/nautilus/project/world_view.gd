extends Node3D
# 场景只显示游戏快照。球面碰撞、动物行为和建筑归属均由 C++ 决定。
const Terrain = preload("res://terrain.gd")
const Models = preload("res://models.gd")
const CombatFeedback = preload("res://combat_feedback.gd")
const WeaponSweep = preload("res://weapon_sweep.gd")
const JumpPreparation = preload("res://jump_preparation.gd")
const CombatDebug = preload("res://combat_debug.gd")
const PlanetSurface = preload("res://planet_surface.gd")
const CombatAnimation = preload("res://combat_animation.gd")
const AnimationBudget=preload("res://animation_budget.gd")
var animation_budget=AnimationBudget.new()
var combat_debug=CombatDebug.new()
var weapon_sweep := WeaponSweep.new()
var enemy_hits := preload("res://enemy_hits.gd").new()
var feedback := CombatFeedback.new()
var sweep_actor:Node3D
var humanoid_visuals:Dictionary={}
const WeaponChange=preload("res://weapon_change.gd")
var weapon_change:WeaponChange
const BowFootwork=preload("res://bow_footwork.gd")
var bow_feet:BowFootwork
const BowVisual=preload("res://bow_visual.gd")
var bow_visual:=BowVisual.new()
var jump_prepare:JumpPreparation
var movement_visual:Dictionary={}
var terrain := Terrain.new()
var art := Models.new()
var surface := PlanetSurface.new(terrain, art)
var combat_animation := CombatAnimation.new(surface, feedback, weapon_sweep)
var stars := Node3D.new()
var actors: Array[Node3D] = []
var arrow_pool=preload("res://object_pool.gd").new()
var render_config:Dictionary={}
var camera := Camera3D.new()
var bow_aim:=false
var aim_elevation:=0.0
var arrow_nodes:Dictionary={}
var sun := DirectionalLight3D.new()
var sky := Environment.new()
var weather_fx := preload("res://cloud_weather.gd").new()
var up_before := Vector3.UP
var heading := Vector3.FORWARD
var visual_facing := Vector3.FORWARD
var lock_target := -1
var lock_id := 0
var target_rows=preload("res://actor_frame.gd").new()
var pose_cache:Dictionary={}
var view_perf:Dictionary={}
var target_ring:=MeshInstance3D.new()
var lock_marker := Label3D.new()
var lock_range_m := 18.0
const VISUAL_TURN_RATE := (PI / 4.0) / 0.15
var yaw := 0.0
const HOME_DISTANCE:=9.928242
var camera_look_up_deg := 60.0
var pitch := atan2(4.4,8.9)
var distance := HOME_DISTANCE
var wanted := HOME_DISTANCE
var extent := 100.0
var star_nodes := {}
const STYLES := [Color.WHITE, Color("#98bd84"),Color("#79afd2"),Color("#d2aa78"),Color("#d6e2e9")]

func _ready() -> void:
	var lines:=PackedStringArray()
	for line in FileAccess.get_file_as_string("res://render_performance.yaml").split("\n"):
		if not line.strip_edges().begins_with("#"):lines.append(line)
	var settings:Variant=JSON.parse_string("\n".join(lines))
	if settings is Dictionary:render_config=settings
	arrow_pool.limit=clampi(int(render_config.get("pool_limit",64)),0,1024)
	feedback.effect_pool.limit=arrow_pool.limit
	movement_visual=JumpPreparation.load_config("res://movement_visual.yaml")
	lock_marker.text="◇"
	lock_marker.billboard=BaseMaterial3D.BILLBOARD_ENABLED
	lock_marker.font_size=44
	var ring:=TorusMesh.new()
	ring.inner_radius=0.45
	ring.outer_radius=0.50
	ring.rings=48
	ring.ring_segments=8
	var highlight:=StandardMaterial3D.new()
	highlight.shading_mode=BaseMaterial3D.SHADING_MODE_UNSHADED
	highlight.albedo_color=Color("#ffcf54")
	target_ring.mesh=ring
	target_ring.material_override=highlight
	target_ring.cast_shadow=GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	add_child(target_ring)
	target_ring.hide()
	add_child(lock_marker)
	lock_marker.hide()
	for node in [terrain,surface,stars,camera,sun,weather_fx,feedback,combat_debug,enemy_hits]: add_child(node)
	camera.current = true
	camera.fov = 49
	sky.background_mode = Environment.BG_COLOR
	sky.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	sky.tonemap_mode = Environment.TONE_MAPPER_ACES
	sun.shadow_enabled = true
	sun.directional_shadow_max_distance = 48.0
	var environment := WorldEnvironment.new()
	environment.environment = sky
	add_child(environment)

func building_model(kind:int,style:int)->Node3D:
	return surface.building_model(kind, style)

func refresh_facility_visuals(game,state:Dictionary)->void:
	surface.refresh_facility_visuals(game, state)

func show_placement(kind:int,style:int,preview:Dictionary)->void:
	surface.show_placement(kind, style, preview)

# 按稳定角色 ID 复用模型及动画缓存，NPC 或队友进出不打断其余角色。
func sync_roster(previous_rows:Array,rows:Array)->void:
	var indices:Dictionary={}
	for i in previous_rows.size():indices[previous_rows[i].id]=i
	var next_actors:Array[Node3D]=[]
	var visuals:Dictionary={}
	var poses:Dictionary={}
	lock_target=-1
	for i in rows.size():
		var row:Dictionary=rows[i]
		if row.id==lock_id:lock_target=i
		if indices.has(row.id):
			var old:int=indices[row.id]
			next_actors.append(actors[old])
			if humanoid_visuals.has(old):visuals[i]=humanoid_visuals[old]
			if pose_cache.has(old):poses[i]=pose_cache[old]
			indices.erase(row.id)
		else:
			var actor:=surface.spawn(["player","rabbit","beast"][row.kind],row.p)
			next_actors.append(actor)
			if row.kind==0:visuals[i]=make_combat_visuals(actor,row.p)
	for old in indices.values():
		var actor:=actors[int(old)]
		if humanoid_visuals.has(old):humanoid_visuals[old].trail.reset()
		animation_budget.rows.erase(actor.get_instance_id())
		actor.hide()
		actor.queue_free()
	# 收包后可能先采集输入，再绘制新一帧。锁定索引和目标数据必须同时切换。
	target_rows.read({"actors":rows})
	actors=next_actors
	humanoid_visuals=visuals
	pose_cache=poses
	if previous_rows[0].id!=rows[0].id:bind_local_visuals()

func bind_local_visuals()->void:
	# 保留玩家 UI 和既有测试引用；实际组件由角色表现容器持有。
	var local:Dictionary=humanoid_visuals[0]
	weapon_change=local.change
	jump_prepare=local.jump
	bow_feet=local.feet
	bow_visual=local.bow

func _spawn_actors(state: Dictionary) -> void:
	for row in state.actors: actors.append(surface.spawn(["player","rabbit","beast"][row.kind],row.p))
	for visual in humanoid_visuals.values():visual.trail.reset()
	humanoid_visuals.clear()
	for k in actors.size():
		if int(state.actors[k].kind)==0:
			humanoid_visuals[k]=make_combat_visuals(actors[k],Vector3(state.actors[k].p))
	bind_local_visuals()
	# 独立隐藏骨架用于固定步采样，不影响画面顿帧、插值或可见角色姿态。
	sweep_actor=surface.spawn("player",state.actors[0].p)
	sweep_actor.hide()

func rebuild(state: Dictionary,data: Dictionary,scenery: Array,planets: Array,keep_camera:bool=false) -> void:
	# 雪原由偏冷的天空光补亮阴影；回到其他星球时恢复暖色日照。
	sky.ambient_light_color = Color("#e8effc") if state.style == 4 else Color("#fff5de")
	sun.light_color = Color("#fff1e3") if state.style == 4 else Color("#ffe4ab")
	if not keep_camera:
		lock_target=-1
		lock_marker.hide()
	for node in arrow_nodes.values():
		if is_instance_valid(node):node.queue_free()
	arrow_nodes.clear()
	arrow_pool.clear()
	weapon_sweep.reset()
	combat_debug.reset()
	camera.h_offset=0.0
	camera.v_offset=0.0
	actors.clear()
	pose_cache.clear()
	animation_budget.reset()
	surface.rebuild(state, data, scenery, render_config, _spawn_actors)
	refresh_stars(state,planets)
	if not keep_camera:
		up_before=state.actors[0].p
		heading=state.actors[0].f
		visual_facing=heading
		wanted=HOME_DISTANCE
		distance=HOME_DISTANCE
		yaw=0
		pitch=atan2(4.4,8.9)
		lock_id=0

# 远处星球迁移或合并时仅重建星图，不重置本地动作与相机。
func refresh_stars(state:Dictionary,planets:Array)->void:
	for node in stars.get_children():
		stars.remove_child(node)
		node.queue_free()
	star_nodes.clear()
	var center:=Vector3.ZERO
	for row in planets:
		if row.id==state.planet_id: center=row.position
	extent=state.radius
	for row in planets:
		if row.id==state.planet_id: continue
		var body:=MeshInstance3D.new()
		body.mesh=SphereMesh.new()
		var mat:=StandardMaterial3D.new()
		mat.shading_mode=BaseMaterial3D.SHADING_MODE_UNSHADED
		mat.albedo_color=STYLES[row.style]
		body.material_override=mat
		stars.add_child(body)
		body.position=(row.position-center)*5*maxf(1.0,state.radius/30.0)
		star_nodes[row.id]=body
		extent=maxf(extent,body.position.length()+state.radius)

func set_bow_aim(active:bool)->void:
	if active==bow_aim:return
	bow_aim=active
	aim_elevation=0

func create_arrow()->Node3D:
	var shaft:=MeshInstance3D.new()
	var mesh:=BoxMesh.new()
	mesh.size=Vector3(.035,.035,.68)
	var material:=StandardMaterial3D.new()
	material.albedo_color=Color("#e9c785")
	mesh.material=material
	shaft.mesh=mesh
	var feathers:=MeshInstance3D.new()
	var tail:=PrismMesh.new()
	tail.size=Vector3(.10,.08,.12)
	feathers.mesh=tail
	feathers.position.z=.28
	shaft.add_child(feathers)
	add_child(shaft)
	return shaft

func draw_arrows(rows:Array)->void:
	var live:Dictionary={}
	for row in rows:
		live[row.id]=true
		if not arrow_nodes.has(row.id):arrow_nodes[row.id]=arrow_pool.acquire(create_arrow)
		var node:Node3D=arrow_nodes[row.id]
		var direction:Vector3=row.direction
		node.position=Vector3(row.p)-direction*.34
		node.look_at(node.position+direction,Vector3.UP if absf(direction.y)<.95 else Vector3.RIGHT)
	for id in arrow_nodes.keys():
		if not live.has(id):
			arrow_pool.recycle(arrow_nodes[id])
			arrow_nodes.erase(id)

func handle_camera_input(event:InputEvent,captured:bool)->bool:
	if captured and event is InputEventMouseMotion:
		rotate_view(event.relative)
		return true
	if event is InputEventMouseButton and event.pressed:
		if event.button_index==MOUSE_BUTTON_WHEEL_UP:
			zoom(.82)
			return true
		if event.button_index==MOUSE_BUTTON_WHEEL_DOWN:
			zoom(1/.82)
			return true
	return false

func rotate_view(delta: Vector2) -> void:
	if bow_aim:
		yaw-=delta.x*.003
		aim_elevation=clampf(aim_elevation-delta.y*.003,-1.1,1.1)
		return
	yaw-=delta.x*.006
	pitch=clampf(pitch+delta.y*.005,-deg_to_rad(camera_look_up_deg) if distance<60 else .02,1.35)

func zoom(factor: float) -> void:
	if bow_aim:return
	wanted=clampf(wanted*factor,2.5,60000)

func overview() -> void:
	set_bow_aim(false)
	lock_target=-1
	wanted=clampf(extent*1.18/sin(deg_to_rad(camera.fov*.5)),2.5,60000)

func pick_star(pixel: Vector2) -> int:
	if distance<140: return 0
	var best:=0
	var depth:=INF
	for id in star_nodes:
		var node: Node3D=star_nodes[id]
		var pos:=node.global_position
		if camera.is_position_behind(pos): continue
		var ray:=(pos-camera.position).normalized()
		var closest:=camera.position+ray*clampf(-camera.position.dot(ray),0,camera.position.distance_to(pos))
		if closest.length()<terrain.radius: continue
		var hit_size:=maxf(9,camera.unproject_position(pos+camera.global_basis.x*node.scale.x*.5).distance_to(camera.unproject_position(pos)))
		var d:=camera.position.distance_to(pos)
		if d<depth and camera.unproject_position(pos).distance_to(pixel)<=hit_size:
			best=id
			depth=d
	return best

func camera_forward() -> Vector3:
	return heading.rotated(up_before,yaw).normalized()

func lock_facing() -> Vector3:
	if lock_target<0:return Vector3.ZERO
	var p:Vector3=target_rows.position_at(lock_target)
	return p.slide(up_before).normalized()

func can_lock(i:int) -> bool:
	return i>0 and target_rows.attackable_at(i) and actors[0].position.distance_to(actors[i].position)<=lock_range_m

func toggle_lock() -> void:
	if lock_target>=0:
		switch_target()
		return
	select_target()
	if lock_target<0:
		heading=visual_facing
		yaw=0

func select_target() -> void:
	var best:=INF
	var center:=get_viewport().get_visible_rect().get_center()
	var selected:=-1
	for i in range(1,target_rows.size()):
		var point:=actors[i].global_position
		if not can_lock(i) or not camera.is_position_in_frustum(point):continue
		var offset:=camera.unproject_position(point)-center
		var score:=offset.length_squared()
		if score<best:
			best=score
			selected=i
	if selected>=0:
		lock_target=selected
		lock_id=target_rows.id_at(selected)

# 使用镜头水平夹角，目标移出画面后仍能判断左右。
func target_bearing(i:int)->float:
	var offset:=actors[i].global_position-camera.global_position
	return atan2(offset.dot(camera.global_basis.x),offset.dot(camera_forward()))

func switch_target()->void:
	if lock_target<0 or lock_target>=target_rows.size():return
	var bearing:=target_bearing(lock_target)
	var side:=0.0 if absf(bearing)<deg_to_rad(1.0) else -signf(bearing)
	var best_rank:=3
	var best_distance:=INF
	var selected:=-1
	for i in range(1,target_rows.size()):
		if i==lock_target or not can_lock(i):continue
		var delta:=wrapf(target_bearing(i)-bearing,-PI,PI)
		var rank:=0
		if side!=0:
			if is_zero_approx(delta):rank=2
			elif delta*side<0:rank=1
		var gap:=actors[0].position.distance_squared_to(actors[i].position)
		if rank<best_rank or (rank==best_rank and gap<best_distance):
			best_rank=rank
			best_distance=gap
			selected=i
	if selected>=0:
		lock_target=selected
		lock_id=target_rows.id_at(selected)
		lock_marker.position=actors[selected].position+target_rows.position_at(selected)*0.95

func set_combat_debug(enabled:bool)->void:
	combat_debug.set_enabled(enabled)
	weapon_sweep.set_debug(enabled,int(feedback.config.get("debug_sample_limit",128)))

func make_combat_visuals(actor:Node3D,p:Vector3)->Dictionary:
	return combat_animation.make_combat_visuals(actor, p, movement_visual)

func sample_combat_pose(q:Dictionary)->PackedVector3Array:
	return combat_animation.sample_combat_pose(sweep_actor, q)

func apply_combat_geometry(geometry:Dictionary)->void:
	feedback.apply_geometry(geometry)
	weapon_sweep.clear_debug()

static func step_dodge_clip(direction:Vector3,forward:Vector3,up:Vector3)->String:
	return CombatAnimation.step_dodge_clip(direction, forward, up)

func draw_combat_actor(actor:Node3D,actor_id:int,p:Vector3,f:Vector3,facing:Vector3,state:Dictionary,visual:Dictionary,dt:float,radius:float,aiming:bool)->void:
	combat_animation.draw_combat_actor(actor, actor_id, p, f, facing, state, visual, dt, radius, aiming, movement_visual)
	# 拖尾仅使用可见武器挂点的实际世界轨迹，随攻击结束自然消散。
	visual.trail.update_trail(self,actor,state.attack,dt,feedback.config,distance<60 and camera.is_position_in_frustum(actor.global_position))

func _draw_actors(state: Dictionary, player: Dictionary, dt: float, landmark_scale: float) -> void:
	for i in range(actors.size()):
		var actor:=actors[i]
		var actor_id:int=target_rows.id_at(i)
		if i==0:
			var combat:Dictionary=state.combat_actors[actor_id]
			# 玩家也用公共帧；UI 调试仍读取独立的详细玩家快照。
			draw_combat_actor(actor,actor_id,player.p,player.f,visual_facing,combat,humanoid_visuals[0],dt,float(state.radius),bool(combat.bow_aim))
		elif state.get("combat_actors",{}).has(actor_id) and target_rows.mode_at(i)!=6:
			var combat:Dictionary=state.combat_actors[actor_id]
			var p:Vector3=target_rows.position_at(i)
			var f:Vector3=target_rows.forward_at(i)
			if not humanoid_visuals.has(i):humanoid_visuals[i]=make_combat_visuals(actor,p)
			draw_combat_actor(actor,actor_id,p,f,f,combat,humanoid_visuals[i],dt,float(state.radius),bool(combat.bow_aim))
		else:
			var p:Vector3=target_rows.position_at(i)
			var f:Vector3=target_rows.forward_at(i)
			var mode:int=target_rows.mode_at(i)
			var dead:bool=mode==6 and target_rows.hp_at(i)<=0
			var frozen:bool=dead or feedback.is_frozen(actor_id)
			var reaction:float=feedback.reaction(actor_id)
			var important:bool=mode!=0 or (lock_target>=0 and actor_id==lock_id) or reaction>0 or frozen
			var desired_scale:=Vector3(1,.85 if mode==1 else 1.0,1)*landmark_scale
			var old:Dictionary=pose_cache.get(i,{})
			# 仅平静且未变换的 NPC 可跳过根节点写入；受击/死亡必须恢复原始姿态。
			if not bool(render_config.get("incremental_pose",true)) or important or bool(old.get("important",true)) or old.get("id",0)!=actor_id or old.get("p",Vector3.ZERO)!=p or old.get("f",Vector3.ZERO)!=f or old.get("scale",Vector3.ZERO)!=desired_scale:
				surface.pose(actor,p,f)
				if target_rows.kind_at(i)!=0:actor.position=terrain.wildlife_foot(p.normalized())
				actor.scale=desired_scale
				pose_cache[i]={"id":actor_id,"p":p,"f":f,"scale":desired_scale,"important":important}
			var walk_left:float=0.18 if old.get("p",p)!=p else maxf(0.0,float(old.get("walk_left",0.0))-dt)
			pose_cache[i]["walk_left"]=walk_left
			animation_budget.update(actor,actor_id,-1 if mode==0 and walk_left>0 else mode,camera,art,dt,important,frozen)
			if dead:
				var fall:float=feedback.death_progress(actor_id)
				actor.rotate_object_local(Vector3.FORWARD,PI*.5*fall)
				actor.position+=p*.25*fall
			elif not frozen:
				feedback.apply_reaction(actor,actor_id)

func _draw_target(state: Dictionary) -> void:
	if lock_target>=0 and (lock_target>=target_rows.size() or target_rows.id_at(lock_target)!=lock_id or not can_lock(lock_target) or distance>=60):
		lock_target=-1
		lock_id=0
	var marked:int=lock_target
	if marked<0 and int(state.attack.stage)>0:
		var selected:int=state.attack.get("debug",{}).get("target_id",0)
		if selected!=0:
			for i in range(1,target_rows.size()):
				if target_rows.id_at(i)==selected and target_rows.hp_at(i)>0:
					marked=i
					break
	target_ring.visible=marked>=0 and distance<60
	if target_ring.visible:
		var normal:Vector3=target_rows.position_at(marked).normalized()
		var foot:Vector3=terrain.wildlife_foot(normal)
		var tangent:Vector3=target_rows.forward_at(marked).normalized()
		var across:=tangent.cross(normal)
		var slope_x:Vector3=terrain.wildlife_foot((foot+across*0.4).normalized())-foot
		var slope_z:Vector3=terrain.wildlife_foot((foot+tangent*0.4).normalized())-foot
		var ground_up:=slope_x.cross(slope_z).normalized()
		target_ring.transform=Transform3D(Basis(Quaternion(Vector3.UP,ground_up)),foot+ground_up*0.06)
	lock_marker.visible=lock_target>=0
	if lock_target>=0:
		lock_marker.position=actors[lock_target].position+target_rows.position_at(lock_target)*0.95

func _position_camera(target: Vector3, up: Vector3, front: Vector3) -> void:
	# 平视后只旋转视线，避免相机沿轨道钻入地下。
	pitch=maxf(pitch,-deg_to_rad(camera_look_up_deg))
	var orbit_pitch:=maxf(pitch,.02)
	camera.position=target+distance*(up*sin(orbit_pitch)-front*cos(orbit_pitch))
	camera.far=distance+extent*2+250
	camera.near=maxf(.05,distance*.0001)
	if bow_aim:
		var side:=front.cross(up).normalized()
		camera.position=actors[0].position+up*1.6+side*.55-front*2.1
		var sight:=front
		sight=sight.rotated(sight.cross(up).normalized(),aim_elevation)
		camera.look_at(camera.position+sight,up)
	elif pitch<.02 and distance<60:
		camera.look_at(camera.position+front*cos(pitch)-up*sin(pitch),up)
	else:
		camera.look_at(target,up)

func _draw_environment(state: Dictionary, up: Vector3, front: Vector3, focus: float) -> void:
	for node in star_nodes.values():
		var diameter:=maxf(state.radius*2,camera.position.distance_to(node.position)*.004)
		node.scale=Vector3.ONE*diameter
	var daylight:=(.72 if state.weather!=0 else 1.0)*(.2+.8*maxf(0,sin((state.day-.25)*TAU)))
	# 环境光只负责补亮背光面，给正午直射下的雪地和人物保留色差。
	sky.ambient_light_energy = lerpf(0.36, 0.40, daylight) if state.style == 4 else lerpf(0.22, 0.42, daylight)
	sun.light_energy = lerpf(0.12, 0.72, daylight)
	sun.position=up*35-front*20-front.cross(up)*15
	sun.look_at(Vector3.ZERO,up)
	# 在与网页相同的线性色域中混合昼夜天空，沙尘和落雪各有自己的天色。
	var sky_color:=Color("#20304c").srgb_to_linear().lerp(Color("#a8d5ce").srgb_to_linear(),daylight)
	if state.weather==2: sky_color=sky_color.lerp(Color("#d3bb92").srgb_to_linear(),.45)
	if state.weather==3: sky_color=sky_color.lerp(Color("#e2eaf1").srgb_to_linear(),.35)
	sky.background_color=sky_color.lerp(Color("#10182c").srgb_to_linear(),focus).linear_to_srgb()
	sky.fog_enabled=state.weather in [4,5] and focus<.2
	sky.fog_density=.012
	weather_fx.draw_weather(state,terrain,camera)

func draw_state(state: Dictionary,dt: float=0.02,impacts:Array=[]) -> void:
	var view_start:int=Time.get_ticks_usec()
	animation_budget.begin()
	feedback.advance(dt)
	feedback.consume(impacts,terrain,state.actors[0].p,state.radius,int(state.actors[0].id))
	target_rows.read(state)
	var player: Dictionary=state.actors[0]
	weapon_sweep.debug_actor_id=int(player.id)
	var up:Vector3=player.p.normalized()
	var transport:=Quaternion(up_before,up)
	heading=(transport*heading).slide(up).normalized()
	# 先跟随球面切平面，再沿最短角转向；中途换向从当前显示姿态继续。
	visual_facing=(transport*visual_facing).slide(up).normalized()
	var angle:=visual_facing.signed_angle_to(player.f,up)
	# 前摇已经逐步转身，模型直接跟随，确保落刀方向和命中判定一致。
	if state.swing>0 or state.dodge_phase>=0 or int(state.attack.stage) in [1,5,6]:
		# 闪避方向立即跟随权威位姿，不等待普通转向插值。
		visual_facing=player.f
	else:
		visual_facing=visual_facing.rotated(up,move_toward(0.0,angle,VISUAL_TURN_RATE*dt))
	up_before=up
	distance=exp(lerpf(log(distance),log(wanted),1-exp(-9*dt)))
	# 大星球要先离开地表再向星心取景；远景适当放大地标，近景仍用真实尺寸。
	var orbit_scale:=maxf(1.0,state.radius/30.0)
	var focus:=smoothstep(35*orbit_scale,125*orbit_scale,distance)
	var landmark_scale:=lerpf(1.0,minf(orbit_scale,5.0),focus)
	surface.scale_landmarks(landmark_scale)
	var actor_start:int=Time.get_ticks_usec()
	_draw_actors(state, player, dt, landmark_scale)
	var actor_ms:float=float(Time.get_ticks_usec()-actor_start)/1000.0
	# F9 采样来自实际公共挂点回调，绿色接触来自权威命中事件。
	for impact in impacts:
		if int(impact.attacker_id)==weapon_sweep.debug_actor_id and (int(impact.flags)&32)!=0 and weapon_sweep.debug_enabled:
			weapon_sweep.debug_contacts.append(Vector3(impact.contact_world))
			if weapon_sweep.debug_contacts.size()>weapon_sweep.debug_sample_limit:weapon_sweep.debug_contacts.pop_front()
	if combat_debug.enabled:
		combat_debug.draw(state,terrain,weapon_sweep,feedback.config,actors,distance<60)
	surface.draw_objects(state, landmark_scale)
	var target:Vector3=(actors[0].position+up*(.6 if state.stance==2 else 1.0))*(1-focus)
	_draw_target(state)
	var front:=heading.rotated(up,yaw)
	_position_camera(target, up, front)
	enemy_hits.refresh(target_rows,actors,camera,impacts,dt)
	surface.residence.cutaway(actors[0].global_position,camera.global_position)
	draw_arrows(state.arrows)
	# 震动只修改相机显示偏移，不写回瞄准方向、角色位置或世界时间。
	var shake:Vector2=feedback.camera_offset() if distance<60 else Vector2.ZERO
	camera.h_offset=shake.x
	camera.v_offset=shake.y
	_draw_environment(state, up, front, focus)
	surface.static_batch.update_shadows(camera.global_position)
	view_perf={"view_ms":float(Time.get_ticks_usec()-view_start)/1000.0,"actors_ms":actor_ms,"batches":surface.static_batch.batches.size(),"instances":surface.static_batch.instance_count,"arrow_pool":arrow_pool.free_nodes.size(),"effect_pool":feedback.effect_pool.free_nodes.size()}
