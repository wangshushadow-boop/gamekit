extends MeshInstance3D
# 使用核心提供的经纬网格，仅生成渲染网格和地表贴合高度。
var radius: float
var width: int
var rows: int
var heights: PackedFloat32Array

func rebuild(data: Dictionary, r: float, style: int) -> void:
	radius = r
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
	for y in range(rows):
		for x in range(width):
			var theta := PI * y / (rows - 1)
			var phi := TAU * (x % (width - 1)) / (width - 1)
			var p := Vector3(sin(theta)*cos(phi), cos(theta), sin(theta)*sin(phi))
			var k := y * width + x
			vertices.append(p * (radius + heights[k]))
			colors.append(palette[data.surfaces[k]])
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
	var result := ArrayMesh.new()
	result.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
	mesh = result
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

func surface_position(p: Vector3, offset: float = 0.0) -> Vector3:
	var x := fposmod(atan2(p.z,p.x),TAU) / TAU * (width-1)
	var y := acos(clampf(p.y,-1.0,1.0)) / PI * (rows-1)
	var ix := mini(width-2, floori(x))
	var iy := mini(rows-2, floori(y))
	var k := iy*width+ix
	var h := lerpf(lerpf(heights[k],heights[k+1],x-ix),lerpf(heights[k+width],heights[k+width+1],x-ix),y-iy)
	return p * (radius+h+offset)
