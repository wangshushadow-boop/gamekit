extends Node3D

# 局部米制空间独立显示，不能把位置归一化为星球法线。
const Parts=preload("res://facility_visual.gd")
var camera:=Camera3D.new()
var scenery:=preload("res://world/cartesian_scenery.gd").new()
var actors:Dictionary={}
var targets:Dictionary={}
var waypoint:=Node3D.new()
var guide:=Label3D.new()
var timeline:=preload("res://simulation/cartesian_timeline.gd").new()

func build(kind:int)->void:
	add_child(camera)
	camera.fov=52.
	camera.make_current()
	var environment:=Environment.new()
	environment.background_mode=Environment.BG_COLOR
	environment.background_color=[Color.BLACK,Color("061024"),Color("282139"),Color("21162f")][kind]
	environment.ambient_light_source=Environment.AMBIENT_SOURCE_COLOR
	environment.ambient_light_color=Color("acbdec")
	environment.ambient_light_energy=.65
	camera.environment=environment
	var key:=DirectionalLight3D.new()
	key.rotation_degrees=Vector3(-50,-35,0)
	key.light_energy=1.4
	key.shadow_enabled=true
	key.directional_shadow_max_distance=36.
	add_child(key)
	add_child(scenery)
	scenery.build(kind)
	add_child(waypoint)
	var ring:=TorusMesh.new()
	ring.inner_radius=.72
	ring.outer_radius=.84
	Parts.part(waypoint,ring,Vector3.UP*.09,Color("ffce64"))
	guide.billboard=BaseMaterial3D.BILLBOARD_ENABLED
	guide.no_depth_test=true
	guide.pixel_size=.009
	guide.position.y=1.85
	guide.modulate=Color("ffe197")
	waypoint.add_child(guide)
	waypoint.hide()

# 机关和封印随队伍进度变化，其他队伍的目标不在本人的投影里。
func update_guide(rows:Array)->bool:
	waypoint.hide()
	for row in rows:
		if not row.has("waypoint"):continue
		var point:Array=row.waypoint
		if point.size()!=3:return false
		var position_m:=Vector3(point[0],point[1],point[2])
		if not position_m.is_finite():return false
		waypoint.position=position_m
		guide.text=row.title+(" · 打开业务中心" if not row.args.is_empty() else "")
		waypoint.show()
		break
	return true

func resident(id:int,local:bool)->Node3D:
	var body:=Node3D.new()
	var accent:=Color("ffd17a") if local else Color("5ef1d4")
	var suit:=Color("e4edf8")
	var dark:=Color("24334b")
	var helmet:=SphereMesh.new()
	helmet.radius=.35
	helmet.height=.7
	Parts.part(body,helmet,Vector3(0,1.42,0),suit)
	Parts.box(body,Vector3(.54,.26,.24),Vector3(0,1.44,-.22),dark)
	Parts.box(body,Vector3(.54,.62,.41),Vector3(0,.83,0),accent)
	Parts.box(body,Vector3(.43,.5,.22),Vector3(0,.86,.29),dark)
	for side in [-1,1]:
		Parts.box(body,Vector3(.19,.55,.27),Vector3(.36*side,.83,0),suit)
		Parts.box(body,Vector3(.22,.52,.33),Vector3(.15*side,.26,0),dark)
	var marker:=CylinderMesh.new()
	marker.top_radius=0.
	marker.bottom_radius=.22
	marker.height=.52
	marker.radial_segments=4
	var facing:=Node3D.new()
	facing.name="Facing"
	facing.position.y=.87
	body.add_child(facing)
	var tip:=Parts.part(facing,marker,Vector3(0,0,-1.18),accent)
	tip.rotation.x=-PI/2
	tip.material_override.shading_mode=BaseMaterial3D.SHADING_MODE_UNSHADED
	var label:=Label3D.new()
	label.name="Identity"
	label.text="我" if local else str(id)
	label.modulate=accent
	label.pixel_size=.008
	label.no_depth_test=true
	label.billboard=BaseMaterial3D.BILLBOARD_ENABLED
	# 新到达的角色可能处于同一点，只错开标签，保持真实位置。
	label.position.y=2.65 if local else 3.25
	body.add_child(label)
	return body

func orient(body:Node3D,direction:Vector3)->void:
	# 身体保持直立，指向标保留太空上升、下降的完整朝向。
	if direction.x!=0. or direction.z!=0.:
		body.rotation.y=atan2(-direction.x,-direction.z)
	var up:=Vector3.BACK if absf(direction.y)>.99 else Vector3.UP
	body.get_node("Facing").global_basis=Basis.looking_at(direction,up)

func sync(packet:Dictionary,now:float)->bool:
	if packet.has("operations") and not update_guide(packet.operations):return false
	var local:Array=[]
	var seen:={}
	for row in packet.residents:
		if not row is Array or row.size()!=3 or not row[1] is Array or not row[2] is Array:return false
		if row[1].size()!=3 or row[2].size()!=3 or seen.has(int(row[0])):return false
		var facing:=Vector3(row[2][0],row[2][1],row[2][2])
		if not facing.is_finite() or facing.is_zero_approx():return false
		seen[int(row[0])]=true
		if int(row[0])==int(packet.self):local=row
	if local.is_empty() or not timeline.confirm(packet,local,now):return false
	targets.clear()
	for row in packet.residents:
		var id:=int(row[0])
		var pos:=Vector3(row[1][0],row[1][1],row[1][2])
		targets[id]=pos
		if not actors.has(id):
			var body:=resident(id,id==int(packet.self))
			add_child(body)
			actors[id]=body
			body.position=pos
		orient(actors[id],Vector3(row[2][0],row[2][1],row[2][2]))
	for id in actors.keys():
		if not targets.has(id):
			actors[id].queue_free()
			actors.erase(id)
	return true

func follow(id:int,dt:float,now:float)->bool:
	if not actors.has(id) or not timeline.advance(now):return false
	for key in actors:
		var node:Node3D=actors[key]
		# 本机只使用原生预测和显示偏移，远端沿用权威位置插值。
		if key==id:
			node.position=timeline.position()+timeline.offset
			orient(node,Vector3(timeline.pose[3],timeline.pose[4],timeline.pose[5]))
		else:node.position=node.position.lerp(targets[key],1.-exp(-22.*dt))
	var center:Vector3=actors[id].position
	scenery.follow(center)
	camera.position=center+Vector3(0,8.5,10)
	camera.look_at(center+Vector3.UP*.85)
	return true
