shader_type spatial;
render_mode cull_disabled, specular_disabled;

uniform sampler2D grass : source_color, repeat_enable, filter_linear_mipmap_anisotropic;
uniform sampler2D leaves : source_color, repeat_enable, filter_linear_mipmap_anisotropic;
varying vec3 ground_position;
varying vec3 ground_normal;

void vertex() {
	ground_position = VERTEX;
	ground_normal = NORMAL;
}

vec3 triplanar(sampler2D tex, vec3 p, vec3 w) {
	return texture(tex,p.yz).rgb*w.x + texture(tex,p.zx).rgb*w.y + texture(tex,p.xy).rgb*w.z;
}

void fragment() {
	vec3 w = pow(abs(normalize(ground_normal)),vec3(8.0));
	w /= max(dot(w,vec3(1.0)),0.001);
	vec3 detail = triplanar(grass,ground_position/8.0,w);
	vec3 litter = triplanar(leaves,ground_position/2.1,w);
	float coverage = smoothstep(0.08,0.88,UV2.x + (detail.g-0.8)*0.65);
	// 压低枯叶的亮度与色差，林下仍与现有低多边形植被共用一套色调。
	litter = mix(vec3(dot(litter,vec3(0.30,0.59,0.11))),litter,0.72)*0.72;
	ALBEDO = mix(COLOR.rgb*detail,litter,coverage*0.78);
	ROUGHNESS = 1.0;
}
