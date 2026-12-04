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
func blade_points(actor:Node3D,key:String,config:Dictionary)->PackedVector3Array:
	if not actor.has_meta("weapon_skeleton") or not actor.has_meta("weapon_mount"):return PackedVector3Array()
	var skeleton:Skeleton3D=actor.get_meta("weapon_skeleton")
	var mount:Node3D=actor.get_meta("weapon_mount")
	var bone:int=actor.get_meta("weapon_bone")
	skeleton.force_update_all_bone_transforms()
	var transform:Transform3D=skeleton.global_transform*skeleton.get_bone_global_pose(bone)*mount.transform
	if key.is_empty() or not config.has(key):return PackedVector3Array()
	var endpoints:Array=config[key]
	var a:=Vector3(float(endpoints[0][0]),float(endpoints[0][1]),float(endpoints[0][2]))
	var b:=Vector3(float(endpoints[1][0]),float(endpoints[1][1]),float(endpoints[1][2]))
	return PackedVector3Array([transform*a,transform*b])

func segment_contact(a:Vector3,b:Vector3,c:Vector3,d:Vector3,radius:float)->PackedVector3Array:
	var pair:PackedVector3Array=Geometry3D.get_closest_points_between_segments(a,b,c,d)
	if pair.size()==2 and pair[0].distance_squared_to(pair[1])<=radius*radius:return pair
	return PackedVector3Array()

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
	var rabbit:bool=int(row.kind)==1
	var radius:float=float(config.get("rabbit_hurt_radius_m",.28) if rabbit else config.get("beast_hurt_radius_m",.48))
	var height:float=float(config.get("rabbit_hurt_height_m",.65) if rabbit else config.get("beast_hurt_height_m",1.65))
	var normal:Vector3=Vector3(row.p).normalized()
	var elevation:float=float(row.get("height_m",0.0))
	return {"a":terrain.surface_position(normal,elevation+radius),"b":terrain.surface_position(normal,elevation+maxf(radius,height-radius)),"r":radius,"up":normal}

func query(q:Dictionary,candidates:Array,actor:Node3D,terrain:Node3D,art:RefCounted,feedback:Node3D)->Variant:
	var config:Dictionary=feedback.config
	if debug_enabled and int(q.get("actor_id",0))==int(debug_actor_id):begin_debug_attack(int(q.get("debug_serial",0)))
	if config.is_empty():return null
	var up:Vector3=Vector3(q.p).normalized()
	var front:Vector3=Vector3(q.f).slide(up).normalized()
	if front.length_squared()<.5:return null
	actor.global_transform=Transform3D(Basis(front.cross(up).normalized(),up,-front),terrain.surface_position(up,float(q.height_m)))
	var blade_key:String=str(q.get("blade",""))
	var clips:Array=feedback.attack_clips(q)
	if clips.is_empty():return null
	var steps:int=clampi(int(config.get("sweep_substeps",4)),1,8)
	var blade_radius:float=float(config.get("blade_radius_m",.09))
	var targets:Array[Dictionary]=[]
	for row in candidates:
		var capsule:Dictionary=hurt_capsule(row,terrain,config)
		capsule.r=float(capsule.r)+blade_radius
		targets.append(capsule)
	var hits:Array=[]
	var seen:Dictionary={}
	var previous:PackedVector3Array=PackedVector3Array()
	for j in range(steps+1):
		var elapsed:float=lerpf(float(q.previous_s),float(q.elapsed_s),float(j)/steps)
		var phase:float=feedback.attack_phase({"animation":q.animation,"elapsed_s":elapsed,"windup_s":q.windup_s,"duration_s":q.duration_s})
		if not art.animate(actor,clips,false,phase):return null
		var blade:PackedVector3Array=blade_points(actor,blade_key,config)
		if blade.size()!=2:return null
		if debug_enabled and int(q.get("actor_id",0))==debug_actor_id:
			debug_samples.append({"a":blade[0],"b":blade[1],"previous":previous.duplicate()})
			if debug_samples.size()>debug_sample_limit:debug_samples.pop_front()
		for i in range(targets.size()):
			if seen.has(i):continue
			var target:Dictionary=targets[i]
			var pair:PackedVector3Array=segment_contact(blade[0],blade[1],target.a,target.b,float(target.r))
			# 连续扫掠补充根、尖及中点轨迹，减少两个动画采样之间的穿透漏检。
			if pair.is_empty() and previous.size()==2:
				for t in [0.0,.25,.5,.75,1.0]:
					pair=segment_contact(previous[0].lerp(previous[1],t),blade[0].lerp(blade[1],t),target.a,target.b,float(target.r))
					if not pair.is_empty():break
			if not pair.is_empty():
				seen[i]=true
				hits.append({"index":i,"point":pair[0]})
				if debug_enabled and int(q.get("actor_id",0))==debug_actor_id:
					debug_contacts.append(pair[0])
					if debug_contacts.size()>debug_sample_limit:debug_contacts.pop_front()
		previous=blade
	return hits

# 线段与局部盒相交的 slab 算法；返回首个接触比例，-1 表示未接触。
func box_contact(a:Vector3,b:Vector3,half:Vector3)->float:
	var delta:=b-a
	var enter:float=0.0
	var leave:float=1.0
	for axis in range(3):
		if absf(delta[axis])<.000001:
			if absf(a[axis])>half[axis]:return -1.0
			continue
		var t1:float=(-half[axis]-a[axis])/delta[axis]
		var t2:float=(half[axis]-a[axis])/delta[axis]
		enter=maxf(enter,minf(t1,t2))
		leave=minf(leave,maxf(t1,t2))
		if enter>leave:return -1.0
	return enter

func query_shield(attacker:Vector3,p:Vector3,f:Vector3,height:float,actor:Node3D,terrain:Node3D,art:RefCounted,config:Dictionary)->Variant:
	if not actor.has_meta("shield_bone") or not actor.has_meta("shield_mount") or config.is_empty():return null
	var up:=p.normalized()
	var front:=f.slide(up).normalized()
	actor.global_transform=Transform3D(Basis(front.cross(up).normalized(),up,-front),terrain.surface_position(up,height))
	# 固定格挡接触姿态；不依赖渲染帧中循环动画所处时间。
	if not art.animate(actor,["sword_block"],false,float(config.shield_guard_phase)):return null
	var skeleton:Skeleton3D=actor.get_meta("weapon_skeleton")
	var group:Node3D=actor.get_meta("shield_mount")
	skeleton.force_update_all_bone_transforms()
	var transform:Transform3D=skeleton.global_transform*skeleton.get_bone_global_pose(int(actor.get_meta("shield_bone")))*group.transform
	var inverse:Transform3D=transform.affine_inverse()
	# 壳角兽没有精确角部武器轨迹，首版以冲撞路径 + 扩张盾牌盒表示接触。
	var start:Vector3=terrain.surface_position(attacker.normalized(),float(config.charge_contact_height_m))
	var finish:Vector3=terrain.surface_position(up,height+float(config.guard_body_height_m))
	var ext:Array=config.shield_half_extents_m
	var half:=Vector3(float(ext[0]),float(ext[1]),float(ext[2]))+Vector3.ONE*float(config.charge_proxy_radius_m)
	var t:float=box_contact(inverse*start,inverse*finish,half)
	return {"hit":t>=0.0,"point":start.lerp(finish,clampf(t,0.0,1.0))}

func update_trail(parent:Node3D,actor:Node3D,attack:Dictionary,dt:float,config:Dictionary,visible:bool)->void:
	trail_time+=dt
	var serial:int=int(attack.get("serial",0))
	if serial>0 and serial!=trail_serial:
		trail_samples.clear() # 避免上一段刀刃轨迹跨越到下一段
		trail_serial=serial
	var lifetime:float=float(config.get("trail_lifetime_s",.14))
	while not trail_samples.is_empty() and trail_time-float(trail_samples[0].time)>lifetime:trail_samples.pop_front()
	if visible and int(attack.stage)==3 and not bool(attack.get("projectile",false)):
		var blade:PackedVector3Array=blade_points(actor,str(attack.get("blade","")),config)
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
