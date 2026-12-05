extends RefCounted
# 只处理无动画的装饰根节点。任何无法完整复制的材质/节点返回原场景路径。
# 按空间块、网格、材质和阴影状态分组，避免全星球一个超大 AABB。
var batches:Array[Dictionary]=[]
var instance_count:int=0
var config:Dictionary={}

func reset()->void:
	batches.clear()
	instance_count=0

func gather(node:Node,relative:Transform3D,out:Array[Dictionary])->bool:
	if node.get_script()!=null or node is AnimationPlayer or node is AnimationTree or node is Skeleton3D or node is Light3D or node is GPUParticles3D or node is CPUParticles3D or node is CollisionObject3D or node is CollisionShape3D or node is AudioStreamPlayer3D or node is Camera3D or node is Decal or node is NavigationRegion3D:return false
	var transform:=relative
	if node is Node3D:
		if not node.visible:return true
		transform=relative*node.transform
	if node is MeshInstance3D:
		var mesh_node:MeshInstance3D=node
		if mesh_node.mesh==null or mesh_node.skin!=null or mesh_node.material_overlay!=null or mesh_node.get_blend_shape_count()>0:return false
		for i in range(mesh_node.get_surface_override_material_count()):
			if mesh_node.get_surface_override_material(i)!=null:return false
		out.append({"mesh":mesh_node.mesh,"material":mesh_node.material_override,"local":transform,"shadow":int(mesh_node.cast_shadow),"layers":mesh_node.layers,"lod":mesh_node.lod_bias})
	elif node is GeometryInstance3D:
		return false
	for child in node.get_children():
		if not gather(child,transform,out):return false
	return true

func build(parent:Node3D,roots:Array[Node3D],settings:Dictionary)->Array[Node3D]:
	reset()
	config=settings.duplicate()
	var fallback:Array[Node3D]=[]
	if not bool(config.get("batch_static",true)):return roots
	var tile:float=maxf(1.0,float(config.get("tile_m",96.0)))
	var groups:Dictionary={}
	for root in roots:
		var meshes:Array[Dictionary]=[]
		var supported:bool=root.get_script()==null
		for child in root.get_children():
			if not gather(child,Transform3D.IDENTITY,meshes):
				supported=false
				break
		if not supported or meshes.is_empty():
			fallback.append(root)
			continue
		var cell:=Vector3i(floori(root.position.x/tile),floori(root.position.y/tile),floori(root.position.z/tile))
		for item in meshes:
			var material_id:int=0 if item.material==null else item.material.get_instance_id()
			var key:String="%s:%d:%d:%d:%d:%f"%[str(cell),item.mesh.get_instance_id(),material_id,item.shadow,item.layers,item.lod]
			if not groups.has(key):
				groups[key]={"mesh":item.mesh,"material":item.material,"shadow":item.shadow,"layers":item.layers,"lod":item.lod,"origin":Vector3(cell)*tile,"records":[]}
			groups[key].records.append({"root":root.transform,"local":item.local})
			instance_count+=1
		# 拷贝完全部网格后才移除原模型；碰撞仍由业务层负责。
		parent.remove_child(root)
		root.queue_free()
	for key in groups:
		var group:Dictionary=groups[key]
		var node:=MultiMeshInstance3D.new()
		var multi:=MultiMesh.new()
		multi.transform_format=MultiMesh.TRANSFORM_3D
		multi.mesh=group.mesh
		multi.instance_count=group.records.size()
		node.multimesh=multi
		node.material_override=group.material
		node.set("cast_shadow",group.shadow)
		node.layers=int(group.layers)
		node.lod_bias=float(group.lod)*float(config.get("mesh_lod_bias",1.0))
		parent.add_child(node)
		node.position=group.origin
		group["node"]=node
		batches.append(group)
	set_scale(1.0)
	return fallback

func set_scale(value:float)->void:
	for group in batches:
		var node:MultiMeshInstance3D=group.node
		var origin:Vector3=group.origin
		var multi:MultiMesh=node.multimesh
		for i in range(group.records.size()):
			multi.set_instance_transform(i,instance_transform(group.records[i],origin,value))

static func instance_transform(record:Dictionary,origin:Vector3,value:float)->Transform3D:
	var root:Transform3D=record.root
	root.basis=root.basis.scaled(Vector3.ONE*value)
	var transform:Transform3D=root*record.local
	transform.origin-=origin
	return transform

func update_shadows(camera_position:Vector3)->void:
	var distance:float=float(config.get("shadow_distance_m",70.0))
	if distance<=0:return
	var padding:float=float(config.get("tile_m",96.0))*sqrt(3.0)+8.0
	for group in batches:
		var node:MultiMeshInstance3D=group.node
		# 按块保守估算；近端原有阴影行为不变。
		var shadow:int=int(group.shadow) if camera_position.distance_to(node.global_position)<=distance+padding else 0
		if int(node.cast_shadow)!=shadow:node.set("cast_shadow",shadow)

func stats()->Dictionary:
	return {"batches":batches.size(),"instances":instance_count}
