extends Node3D
# 云带按球面分区。每个分区使用独立的随机序列，镜头只裁剪近景粒子。
const CELL_COUNT := 64
const VOLUME := preload("res://weather_volume.gdshader")
const FALL := preload("res://weather_fall.gdshader")
var cells:Array[Dictionary]=[]
var volume_mesh:=SphereMesh.new()
var drops:=MultiMesh.new()
var planet_key:=-1
var rain_strength:=0.0
var last_time:=-1.0
var fall_kind:=1

func _ready()->void:
	volume_mesh.radial_segments=20
	volume_mesh.rings=10
	volume_mesh.radius=.5
	volume_mesh.height=1.
	drops.transform_format=MultiMesh.TRANSFORM_3D
	drops.mesh=QuadMesh.new()
	drops.instance_count=2400
	for i in drops.instance_count:
		drops.set_instance_transform(i,Transform3D.IDENTITY)

func volume(parent:Node3D, curtain:bool)->MeshInstance3D:
	var mesh:=MeshInstance3D.new()
	var material:=ShaderMaterial.new()
	material.shader=VOLUME
	material.set_shader_parameter("curtain",curtain)
	mesh.mesh=volume_mesh
	mesh.material_override=material
	mesh.cast_shadow=GeometryInstance3D.SHADOW_CASTING_SETTING_OFF if curtain else GeometryInstance3D.SHADOW_CASTING_SETTING_ON
	parent.add_child(mesh)
	return mesh

func reset(key:int)->void:
	for cell in cells: cell.root.queue_free()
	cells.clear()
	planet_key=key
	last_time=-1.
	var rng:=RandomNumberGenerator.new()
	rng.seed=key
	var longitude:=rng.randf()*TAU
	for i in CELL_COUNT:
		var y:=1.-2.*i/(CELL_COUNT-1.)
		var angle:=longitude+i*2.39996323
		var ring:=sqrt(maxf(0.,1.-y*y))
		var normal:=Vector3(ring*cos(angle),y,ring*sin(angle))
		var east:=Vector3(-sin(angle),0,cos(angle))
		var root:=Node3D.new()
		add_child(root)
		var cloud:=volume(root,false)
		var mist:=volume(root,true)
		var flakes:=MultiMeshInstance3D.new()
		flakes.multimesh=drops
		var mat:=ShaderMaterial.new()
		mat.shader=FALL
		flakes.material_override=mat
		flakes.cast_shadow=GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
		root.add_child(flakes)
		cells.append({"root":root,"cloud":cloud,"mist":mist,"flakes":flakes,"mat":mat,
			"normal":normal,"east":east,"key":rng.randi(),"period":rng.randf_range(23.,49.),
			"offset":rng.randf_range(0.,49.),"epoch":-1,"a":[],"b":[]})

func sample_shape(key:int,epoch:int)->Array:
	var rng:=RandomNumberGenerator.new()
	rng.seed=hash(Vector2i(key,epoch))
	return [Vector2(rng.randf_range(-.14,.14),rng.randf_range(-.14,.14)),
		Vector3(rng.randf_range(.20,.36),rng.randf_range(.018,.065),rng.randf_range(.15,.29)),
		rng.randf(),rng.randf_range(.085,.14)]

func draw_weather(state:Dictionary,terrain:Node3D,camera:Camera3D)->void:
	var key:=hash([int(state.seed),int(state.planet_id)])
	if key!=planet_key: reset(key)
	var t:=float(state.universe_tick)*.02
	var wet:=float(state.seasonal_moisture)
	var active:bool=state.weather in [1,2,3,5]
	var target:=1. if active else 0.
	rain_strength=target if last_time<0. or absf(t-last_time)>5. else move_toward(rain_strength,target,absf(t-last_time)*.35)
	last_time=t
	if active: fall_kind=3 if state.style==4 else (2 if state.weather==2 else 1)
	var daylight:=.2+.8*maxf(0.,sin((float(state.day)-.25)*TAU))
	var radius:=float(state.radius)
	for cell in cells:
		var clock:float=(t+cell.offset)/cell.period
		var epoch:=floori(clock)
		if cell.epoch!=epoch:
			cell.a=sample_shape(cell.key,epoch)
			cell.b=sample_shape(cell.key,epoch+1)
			cell.epoch=epoch
		var f:=smoothstep(0.,1.,clock-epoch)
		var a:Array=cell.a
		var b:Array=cell.b
		var density:=lerpf(a[2],b[2],f)
		var cover:=smoothstep(.0,.16,wet*.64+.08+rain_strength*.14-density)
		cell.root.visible=cover>.005
		if not cell.root.visible: continue
		var shift:Vector2=a[0].lerp(b[0],f)
		var normal:Vector3=(cell.normal+cell.east*shift.x+cell.normal.cross(cell.east)*shift.y).normalized()
		var east:Vector3=cell.east.slide(normal).normalized()
		var root:Node3D=cell.root
		root.transform=Transform3D(Basis(east,normal,east.cross(normal)),terrain.surface_position(normal))
		var size:Vector3=a[1].lerp(b[1],f)*radius
		var height:=lerpf(a[3],b[3],f)*radius
		cell.cloud.position.y=height
		cell.cloud.scale=size*2.
		var cm:ShaderMaterial=cell.cloud.material_override
		cm.set_shader_parameter("strength",cover)
		cm.set_shader_parameter("variation",float(cell.key%263)+fmod(t*.008,10000.))
		cm.set_shader_parameter("daylight",daylight)
		# 云底厚实的内部才出现降水，薄边保持干燥。
		var intensity:=rain_strength*cover*smoothstep(.018,.043,size.y/radius)
		var footprint:=Vector2(size.x,size.z)*lerpf(.36,.65,intensity)
		var ceiling:=height-size.y*.55
		cell.mist.visible=intensity>.01
		cell.flakes.visible=cell.mist.visible and camera.position.distance_to(root.position)<footprint.length()+95.
		if not cell.mist.visible: continue
		cell.mist.position.y=ceiling*.46
		cell.mist.scale=Vector3(footprint.x*2.,ceiling*1.15,footprint.y*2.)
		var mm:ShaderMaterial=cell.mist.material_override
		mm.set_shader_parameter("strength",intensity)
		mm.set_shader_parameter("daylight",daylight)
		mm.set_shader_parameter("tint",Color.SANDY_BROWN if fall_kind==2 else Color.LIGHT_STEEL_BLUE)
		if not cell.flakes.visible: continue
		cell.flakes.custom_aabb=AABB(Vector3(-footprint.x-2.,-2.,-footprint.y-2.),Vector3(2.*footprint.x+4.,ceiling+4.,2.*footprint.y+4.))
		cell.mat.set_shader_parameter("kind",fall_kind)
		cell.mat.set_shader_parameter("strength",intensity)
		cell.mat.set_shader_parameter("fall_height",ceiling)
		cell.mat.set_shader_parameter("footprint",footprint)
		cell.mat.set_shader_parameter("seconds",fmod(t,65536.)+float(cell.key%47))
