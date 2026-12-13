shader_type spatial;
render_mode cull_disabled;

uniform sampler2D sand : source_color, repeat_enable, filter_linear_mipmap_anisotropic;
uniform sampler2D waves : repeat_enable, filter_linear_mipmap;
varying vec3 point;
varying vec3 slope;

void vertex() {
	point = VERTEX;
	slope = NORMAL;
}

void fragment() {
	vec3 n = normalize(slope);
	vec3 w = pow(abs(n),vec3(6.0));
	w /= dot(w,vec3(1.0));
	vec3 p = point / 9.0;
	vec3 grain = texture(sand,p.yz).rgb*w.x + texture(sand,p.zx).rgb*w.y + texture(sand,p.xy).rgb*w.z;
	float value = dot(grain,vec3(0.30,0.59,0.11));
	vec3 beach = vec3(0.58,0.55,0.47)*(0.62+value*0.65);
	vec3 wet = grain*vec3(0.78,0.83,0.80);
	// UV2.x 来自海水和河流分类；水线上的湿沙在地表色与浅水色间连续过渡。
	float shore = UV2.x + (value-0.4)*0.06;
	vec3 land = mix(beach,wet,smoothstep(0.08,0.40,shore));
	land = mix(land,COLOR.rgb*(0.60+value*0.50),UV2.y);
	float water = smoothstep(0.43,0.55,shore);
	vec3 sea = mix(vec3(0.26,0.47,0.47),vec3(0.13,0.32,0.39),smoothstep(0.48,0.98,shore));
	ALBEDO = mix(land,sea,water);
	ROUGHNESS = mix(0.96,0.31,water);
	SPECULAR = mix(0.08,0.40,water);
	if (water > 0.0) {
		// 三个切平面沿球面混合波纹，南北极也保持连续。
		vec2 drift = vec2(0.022,-0.014)*TIME;
		vec2 a = texture(waves,point.yz/4.0+drift).rg*2.0-1.0;
		vec2 b = texture(waves,point.zx/4.0+drift).rg*2.0-1.0;
		vec2 c = texture(waves,point.xy/4.0+drift).rg*2.0-1.0;
		vec3 ripple = vec3(0.0,a.x,a.y)*w.x + vec3(b.y,0.0,b.x)*w.y + vec3(c.x,c.y,0.0)*w.z;
		NORMAL = normalize(NORMAL + mat3(VIEW_MATRIX)*mat3(MODEL_MATRIX)*(ripple-n*dot(n,ripple))*0.36*water);
	}
}
