extends MeshInstance3D
# 使用核心提供的经纬网格，仅生成渲染网格和地表贴合高度。
var radius: float
var home_basis: Basis
var width: int
var rows: int
var heights: PackedFloat32Array
var shore_vertices := PackedVector3Array()

func rebuild(data: Dictionary, r: float, style: int, tree_sites: PackedVector3Array) -> void:
	radius = r
	home_basis = Basis(Vector3.RIGHT,6.0/r)
	width = data.width
	rows = data.height
	heights = data.heights
	var palette: Array[Color] = [Color("#749976"), Color("#76b8d9"), Color("#65b6d3"), Color("#859282")]
	if style == 3:
		palette.assign([Color("#e6c28a"),Color("#367d9c"),Color("#409ca6"),Color("#bc8b66")])
	elif style == 4:
		palette.assign([Color("#e1edf0"),Color("#729dca"),Color("#91c5df"),Color("#b4c9df")])
	elif style == 2:
		palette.assign([Color("#c1d99a"),Color("#5baecf"),Color("#82cee1"),Color("#9cad8f")])
	var vertices := PackedVector3Array()
	var normals := PackedVector3Array()
	var colors := PackedColorArray()
	var indices := PackedInt32Array()
	var surface_mask := PackedVector2Array()
	for y in range(rows):
		for x in range(width):
			var theta := PI * y / (rows - 1)
			var phi := TAU * (x % (width - 1)) / (width - 1)
			var p := Vector3(sin(theta)*cos(phi), cos(theta), sin(theta)*sin(phi))
			var k := y * width + x
			vertices.append(p * (radius + heights[k]))
			colors.append(palette[data.surfaces[k]])
			if style == 1:
				# 林地遮罩只在生成网格时计算；水岸、河流和山岩保留原有颜色。
				var nearest_sq := 64.0
				if data.surfaces[k] == 0:
					for site in tree_sites:
						nearest_sq = minf(nearest_sq, p.distance_squared_to(site) * radius * radius)
				surface_mask.append(Vector2(1.0 - smoothstep(4.0, 60.0, nearest_sq),0))
			elif style in [2,3,4]:
				var kind: int = data.surfaces[k]
				surface_mask.append(Vector2(float(kind in [1,2]),float(kind == 3)))
			if y < rows - 1 and x < width - 1:
				indices.append_array(PackedInt32Array([k,k+width,k+1,k+1,k+width,k+width+1]))
	# 用实际高差计算坡面法线，经度方向跨接缝取样。
	for y in range(rows):
		for x in range(width):
			if y==0 or y==rows-1:
				normals.append(Vector3.UP if y==0 else Vector3.DOWN)
				continue
			var east:=vertices[y*width+posmod(x+1,width-1)]-vertices[y*width+posmod(x-1,width-1)]
			var south:=vertices[(y+1)*width+x]-vertices[(y-1)*width+x]
			normals.append(east.cross(south).normalized())
	var arrays := []
	arrays.resize(Mesh.ARRAY_MAX)
	arrays[Mesh.ARRAY_VERTEX] = vertices
	arrays[Mesh.ARRAY_NORMAL] = normals
	arrays[Mesh.ARRAY_COLOR] = colors
	arrays[Mesh.ARRAY_INDEX] = indices
	if not surface_mask.is_empty():
		arrays[Mesh.ARRAY_TEX_UV2] = surface_mask
	var result := ArrayMesh.new()
	result.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
	mesh = result
	shore_vertices = vertices
	if style == 4:
		var winter := ShaderMaterial.new()
		winter.shader = preload("res://snow_ground.gdshader")
		winter.set_shader_parameter("powder",preload("res://art/powder_snow/color.jpg"))
		winter.set_shader_parameter("snow_normal",preload("res://art/powder_snow/normal.jpg"))
		winter.set_shader_parameter("worn_snow",preload("res://art/worn_snow/color.jpg"))
		winter.set_shader_parameter("ice",preload("res://art/lake_ice/color.ktx2"))
		winter.set_shader_parameter("ice_normal",preload("res://art/lake_ice/normal.ktx2"))
		winter.set_shader_parameter("fractures",preload("res://lake_fractures.tres"))
		winter.set_shader_parameter("home",Vector3.UP*(radius+heights[0]))
		material_override = winter
		return
	if style == 3:
		var desert := ShaderMaterial.new()
		desert.shader = preload("res://desert_ground.gdshader")
		desert.set_shader_parameter("sand",preload("res://art/desert_sand/color.ktx2"))
		desert.set_shader_parameter("ridges",preload("res://art/desert_sand/normal.ktx2"))
		material_override = desert
		return
	if style == 2:
		var ocean := ShaderMaterial.new()
		ocean.shader = preload("res://ocean_shore.gdshader")
		ocean.set_shader_parameter("sand",preload("res://art/coast_sand/coast_sand.jpg"))
		ocean.set_shader_parameter("waves",preload("res://art/ocean_normal/ocean_normal.png"))
		material_override = ocean
		return
	if style == 1:
		var forest := ShaderMaterial.new()
		forest.shader = preload("res://forest_floor.gdshader")
		forest.set_shader_parameter("grass",preload("res://ground_texture.tres"))
		forest.set_shader_parameter("leaves",preload("res://art/forest_floor/forest_floor.jpg"))
		material_override = forest
		return
	var material := StandardMaterial3D.new()
	# 用米制三平面投影覆盖整个球面；缩远时由 mipmap 滤掉地面细纹。
	material.albedo_texture = preload("res://ground_texture.tres")
	material.uv1_triplanar = true
	material.uv1_scale = Vector3.ONE / 8.0
	material.texture_filter = BaseMaterial3D.TEXTURE_FILTER_LINEAR_WITH_MIPMAPS_ANISOTROPIC
	material.roughness = 1.0
	material.metallic_specular = 0.0
	material.vertex_color_use_as_albedo = true
	material.vertex_color_is_srgb = true
	material.cull_mode = BaseMaterial3D.CULL_DISABLED
	material_override = material

func plant_ferns(parent: Node3D, sites: PackedVector3Array, data: Dictionary, seed_value: int) -> void:
	# glTF 将四株蕨类排成展览网格；取各自网格，在树下单独摆放。
	var source := preload("res://art/fern/fern_02.gltf").instantiate()
	var variants := source.find_children("*","MeshInstance3D",true,false)
	var leaf_material := ShaderMaterial.new()
	leaf_material.shader = preload("res://fern.gdshader")
	leaf_material.set_shader_parameter("leaf_color",preload("res://art/fern/textures/fern_02_diff_1k.jpg"))
	leaf_material.set_shader_parameter("leaf_alpha",preload("res://art/fern/textures/fern_02_alpha_1k.png"))
	var rng := RandomNumberGenerator.new()
	rng.seed = seed_value
	var vertices: PackedVector3Array = mesh.surface_get_arrays(0)[Mesh.ARRAY_VERTEX]
	for site in sites:
		var east := site.cross(Vector3.RIGHT if absf(site.y) > 0.9 else Vector3.UP).normalized()
		for i in range(3):
			var offset := east.rotated(site,rng.randf_range(0,TAU)) * rng.randf_range(1.2,3.8)
			var up := (site * radius + offset).normalized()
			var x := fposmod(atan2(up.z,up.x),TAU) / TAU * (width-1)
			var y := acos(clampf(up.y,-1,1)) / PI * (rows-1)
			if data.surfaces[roundi(y)*width+roundi(x)] != 0: continue
			var contact = ground_contact(vertices,up,floori(x),floori(y))
			if contact == null: continue
			var fern := MeshInstance3D.new()
			fern.mesh = variants[rng.randi_range(0,variants.size()-1)].mesh
			fern.material_override = leaf_material
			fern.visibility_range_end = 32
			fern.visibility_range_end_margin = 3
			var forward := east.slide(up).normalized().rotated(up,rng.randf_range(0,TAU))
			var basis := Basis(forward.cross(up),up,-forward)
			fern.transform = Transform3D(basis.scaled(Vector3.ONE*rng.randf_range(0.65,1.15)),contact-up*0.015)
			parent.add_child(fern)
	source.free()

# 小型植被直接贴合显示三角面，避免粗网格的球面插值使叶根悬空。
func ground_contact(vertices: PackedVector3Array, up: Vector3, x: int, y: int) -> Variant:
	for row in range(maxi(0,y-1),mini(rows-1,y+2)):
		var k := row*width + mini(x,width-2)
		var a := vertices[k+width]
		var b := vertices[k+1]
		var hit = Geometry3D.ray_intersects_triangle(Vector3.ZERO,up,vertices[k],a,b)
		if hit != null: return hit
		hit = Geometry3D.ray_intersects_triangle(Vector3.ZERO,up,b,a,vertices[k+width+1])
		if hit != null: return hit
	return null

func surface_position(p: Vector3, offset: float = 0.0) -> Vector3:
	var local:=home_basis*p
	if local.y>0:
		var foot:=local*(radius/local.y)
		if absf(foot.x)<=3 and absf(foot.z)<=2.5:
			return p*((radius+0.5)/local.y+offset)
		if absf(foot.x)<=0.84 and foot.z>2.5 and foot.z<4.5:
			return p*((radius+0.1*ceilf((4.5-foot.z)/0.4))/local.y+offset)
	var x := fposmod(atan2(p.z,p.x),TAU) / TAU * (width-1)
	var y := acos(clampf(p.y,-1.0,1.0)) / PI * (rows-1)
	var ix := mini(width-2, floori(x))
	var iy := mini(rows-2, floori(y))
	var k := iy*width+ix
	var h := lerpf(lerpf(heights[k],heights[k+1],x-ix),lerpf(heights[k+width],heights[k+width+1],x-ix),y-iy)
	return p * (radius+h+offset)

func wildlife_foot(p:Vector3)->Vector3:
	var local:=home_basis*p
	if local.y>0:
		var foot:=local*(radius/local.y)
		if (absf(foot.x)<=3 and absf(foot.z)<=2.5) or (absf(foot.x)<=0.84 and foot.z>2.5 and foot.z<4.5):
			return surface_position(p)
	return prop_foot(p)+p*0.06

func prop_foot(p: Vector3) -> Vector3:
	var x := floori(fposmod(atan2(p.z,p.x),TAU) / TAU * (width-1))
	var y := floori(acos(clampf(p.y,-1,1)) / PI * (rows-1))
	var contact = ground_contact(shore_vertices,p,x,y)
	return (contact if contact != null else surface_position(p)) - p*0.06
