shader_type spatial;
render_mode cull_disabled;

uniform sampler2D sand : source_color, repeat_enable, filter_linear_mipmap_anisotropic;
uniform sampler2D ridges : repeat_enable, filter_linear_mipmap_anisotropic;
varying vec3 point;
varying vec3 slope;

void vertex() {
	point = VERTEX;
	slope = NORMAL;
}

void fragment() {
	vec3 n = normalize(slope);
	vec3 w = pow(abs(n),vec3(8.0));
	w /= dot(w,vec3(1.0));
	vec3 uv = point / 4.0;
	vec3 sand_color = texture(sand,uv.yz).rgb*w.x + texture(sand,uv.zx).rgb*w.y + texture(sand,uv.xy).rgb*w.z;
	vec2 a = texture(ridges,uv.yz).rg*2.0-1.0;
	vec2 b = texture(ridges,uv.zx).rg*2.0-1.0;
	vec2 c = texture(ridges,uv.xy).rg*2.0-1.0;
	vec3 bump = vec3(0.0,a.x,a.y)*w.x + vec3(b.y,0.0,b.x)*w.y + vec3(c.x,c.y,0.0)*w.z;
	// 将低地水域、干沙与高处裸岩分开。沙纹随球面改变方向，在水面淡出。
	float water = smoothstep(0.40,0.64,UV2.x);
	float grains = dot(sand_color,vec3(0.30,0.59,0.11));
	vec3 dry = vec3(0.58,0.48,0.35)*(0.72+grains*0.85);
	vec3 rock = vec3(0.48,0.31,0.22)*(0.7+0.5*sand_color.r);
	vec3 land = mix(dry,rock,smoothstep(0.18,0.9,UV2.y));
	land *= 1.0-0.24*smoothstep(0.05,0.42,UV2.x);
	ALBEDO = mix(land,mix(vec3(0.23,0.43,0.36),vec3(0.12,0.32,0.34),UV2.x),water);
	NORMAL = normalize(NORMAL + mat3(VIEW_MATRIX)*mat3(MODEL_MATRIX)*(bump-n*dot(n,bump))*0.65*(1.0-water));
	ROUGHNESS = mix(0.96,0.4,water);
	SPECULAR = mix(0.08,0.3,water);
}
