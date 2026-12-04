extends RefCounted
# 只做武器几何与拖尾，不访问游戏 API，不修改权威状态。
var trail_samples:Array[Dictionary]=[]
var trail_mesh:MeshInstance3D
var trail_material:StandardMaterial3D
var trail_time:float=0.0
var trail_serial:int=0
var debug_enabled:bool=false
var debug_samples:Array[Dictionary]=[]
var debug_contacts:Array[Vector3]=[]
var debug_serial:int=0
var debug_sample_limit:int=128

var debug_actor_id:int=0
func reset()->void:
	clear_debug()
	trail_samples.clear()
	trail_time=0.0
	trail_serial=0
	if is_instance_valid(trail_mesh):trail_mesh.queue_free()
	trail_mesh=null

# 使用真实骨骼姿态、武器挂点及装备局部米制尺寸。
# 剑用刀刃根/尖，斧和工具用刃口横向端点，不将整个手臂当武器。
func socket_transform(actor:Node3D,socket:int,visual:String="")->Transform3D:
	if not actor.has_meta("weapon_skeleton"):return Transform3D(Basis(Vector3.ZERO,Vector3.ZERO,Vector3.ZERO),Vector3.ZERO)
	var skeleton:Skeleton3D=actor.get_meta("weapon_skeleton")
	# 次手攻击与格挡按实际可见装备选择挂点，不能用固定盾牌代理。
	if socket==1 and visual!="":
		for part in actor.get_meta("gear_parts",[]):
			var group:Node3D=part[1]
			if part[0]==visual and group.visible and group.has_meta("off_hand_bone"):
				skeleton.force_update_all_bone_transforms()
				return skeleton.global_transform*skeleton.get_bone_global_pose(int(group.get_meta("off_hand_bone")))*group.transform
		return Transform3D(Basis(Vector3.ZERO,Vector3.ZERO,Vector3.ZERO),Vector3.ZERO)
	var mount_key:String=["weapon_mount","shield_mount","bow_mount"][clampi(socket,0,2)]
	var bone_key:String=["weapon_bone","shield_bone","bow_bone"][clampi(socket,0,2)]
	if not actor.has_meta(mount_key) or not actor.has_meta(bone_key):return Transform3D(Basis(Vector3.ZERO,Vector3.ZERO,Vector3.ZERO),Vector3.ZERO)
	var mount:Node3D=actor.get_meta(mount_key)
	var bone:int=actor.get_meta(bone_key)
	skeleton.force_update_all_bone_transforms()
	return skeleton.global_transform*skeleton.get_bone_global_pose(bone)*mount.transform

func record_pose(q:Dictionary,transform:Transform3D,config:Dictionary)->void:
	if not debug_enabled or int(q.actor_id)!=debug_actor_id or int(q.serial)==0:return
	begin_debug_attack(int(q.serial))
	var key:String=str(q.blade)
	if not config.has(key):return
	var endpoints:Array=config[key]
	var a:Vector3=transform*Vector3(float(endpoints[0][0]),float(endpoints[0][1]),float(endpoints[0][2]))
	var b:Vector3=transform*Vector3(float(endpoints[1][0]),float(endpoints[1][1]),float(endpoints[1][2]))
	var previous:=PackedVector3Array()
	if not debug_samples.is_empty():previous=PackedVector3Array([debug_samples[-1].a,debug_samples[-1].b])
	debug_samples.append({"a":a,"b":b,"previous":previous})
	if debug_samples.size()>debug_sample_limit:debug_samples.pop_front()

func blade_points(actor:Node3D,key:String,config:Dictionary,socket:int=0,visual:String="")->PackedVector3Array:
	var transform:Transform3D=socket_transform(actor,socket,visual)
	if absf(transform.basis.determinant())<.000001:return PackedVector3Array()
	if key.is_empty() or not config.has(key):return PackedVector3Array()
	var endpoints:Array=config[key]
	var a:=Vector3(float(endpoints[0][0]),float(endpoints[0][1]),float(endpoints[0][2]))
	var b:=Vector3(float(endpoints[1][0]),float(endpoints[1][1]),float(endpoints[1][2]))
	return PackedVector3Array([transform*a,transform*b])

func clear_debug()->void:
	debug_samples.clear()
	debug_contacts.clear()
	debug_serial=0

func begin_debug_attack(serial:int)->void:
	if not debug_enabled or serial==debug_serial:return
	clear_debug()
	debug_serial=serial

func set_debug(enabled:bool,limit:int=128)->void:
	debug_enabled=enabled
	debug_sample_limit=clampi(limit,8,512)
	clear_debug()

# 绘制与实际扫掠使用完全相同的胶囊端点和半径；刀刃厚度只在碰撞时叠加。
func hurt_capsule(row:Dictionary,terrain:Node3D,config:Dictionary)->Dictionary:
	var kind:String=["human","rabbit","beast"][clampi(int(row.kind),0,2)]
	var body:Dictionary=config.bodies[kind]
	var radius:float=float(body.radius)
	var height:float=float(body.height)
	var normal:Vector3=Vector3(row.p).normalized()
	var elevation:float=float(row.get("height_m",0.0))
	return {"a":terrain.surface_position(normal,elevation+radius),"b":terrain.surface_position(normal,elevation+maxf(radius,height-radius)),"r":radius,"up":normal}

func update_trail(parent:Node3D,actor:Node3D,attack:Dictionary,dt:float,config:Dictionary,visible:bool)->void:
	trail_time+=dt
	var serial:int=int(attack.get("serial",0))
	if serial>0 and serial!=trail_serial:
		trail_samples.clear() # 避免上一段刀刃轨迹跨越到下一段
		trail_serial=serial
	var lifetime:float=float(config.get("trail_lifetime_s",.14))
	while not trail_samples.is_empty() and trail_time-float(trail_samples[0].time)>lifetime:trail_samples.pop_front()
	if visible and int(attack.stage)==3 and not bool(attack.get("projectile",false)):
		var blade:PackedVector3Array=blade_points(actor,str(attack.get("blade","")),config,int(attack.get("socket",0)),str(attack.get("visual","")))
		if blade.size()==2:
			if trail_samples.is_empty() or Vector3(trail_samples[-1].b).distance_squared_to(blade[1])>0.000001:
				trail_samples.append({"a":blade[0],"b":blade[1],"time":trail_time})
			while trail_samples.size()>clampi(int(config.get("trail_max_samples",12)),2,64):trail_samples.pop_front()
	if trail_samples.size()<2 or not visible:
		if is_instance_valid(trail_mesh):trail_mesh.hide()
		if not visible:trail_samples.clear()
		return
	if not is_instance_valid(trail_mesh):
		trail_mesh=MeshInstance3D.new()
		parent.add_child(trail_mesh)
		trail_material=StandardMaterial3D.new()
		trail_material.shading_mode=BaseMaterial3D.SHADING_MODE_UNSHADED
		trail_material.transparency=BaseMaterial3D.TRANSPARENCY_ALPHA
		trail_material.cull_mode=BaseMaterial3D.CULL_DISABLED
		trail_material.vertex_color_use_as_albedo=true
		trail_mesh.material_override=trail_material
	var mesh:=ImmediateMesh.new()
	mesh.surface_begin(Mesh.PRIMITIVE_TRIANGLES)
	for i in range(trail_samples.size()-1):
		var a:Dictionary=trail_samples[i]
		var b:Dictionary=trail_samples[i+1]
		for vertex in [[a,"a"],[a,"b"],[b,"b"],[a,"a"],[b,"b"],[b,"a"]]:
			var row:Dictionary=vertex[0]
			var alpha:float=clampf(1.0-(trail_time-float(row.time))/lifetime,0.0,1.0)*.55
			mesh.surface_set_color(Color(.86,.94,1,alpha))
			mesh.surface_add_vertex(trail_mesh.to_local(Vector3(row[vertex[1]])))
	mesh.surface_end()
	trail_mesh.mesh=mesh
	trail_mesh.show()
