shader_type spatial;
render_mode cull_disabled;

uniform sampler2D powder : source_color, repeat_enable, filter_linear_mipmap_anisotropic;
uniform sampler2D snow_normal : repeat_enable, filter_linear_mipmap_anisotropic;
uniform sampler2D worn_snow : source_color, repeat_enable, filter_linear_mipmap_anisotropic;
uniform sampler2D ice : source_color, repeat_enable, filter_linear_mipmap_anisotropic;
uniform sampler2D ice_normal : repeat_enable, filter_linear_mipmap_anisotropic;
uniform vec3 home;
varying vec3 point;
varying vec3 slope;

void vertex() {
	point = VERTEX;
	slope = NORMAL;
}

vec3 sample_surface(sampler2D tex, vec3 p, vec3 w) {
	return texture(tex,p.yz).rgb*w.x + texture(tex,p.zx).rgb*w.y + texture(tex,p.xy).rgb*w.z;
}

vec3 relief(sampler2D tex, vec3 p, vec3 w, vec3 n) {
	vec2 x = texture(tex,p.yz).rg*2.0-1.0;
	vec2 y = texture(tex,p.zx).rg*2.0-1.0;
	vec2 z = texture(tex,p.xy).rg*2.0-1.0;
	vec3 bump = vec3(0.0,x.x,x.y)*w.x + vec3(y.y,0.0,y.x)*w.y + vec3(z.x,z.y,0.0)*w.z;
	return bump - n*dot(n,bump);
}

void fragment() {
	vec3 n = normalize(slope);
	vec3 w = pow(abs(n),vec3(8.0));
	w /= dot(w,vec3(1.0));
	// 依照核心水域生成冰岸；雪坡只在陡峭高地露出底岩。
	float frozen = smoothstep(0.38,0.72,UV2.x);
	float bank = smoothstep(0.12,0.45,UV2.x)*(1.0-frozen);
	vec3 surface_color = vec3(0.0);
	vec3 bump = vec3(0.0);
	if (frozen < 1.0) {
		vec3 snow = sample_surface(powder,point/2.0,w);
		float grain = dot(snow,vec3(0.30,0.59,0.11));
		surface_color = vec3(0.54,0.62,0.72)*(0.55+0.47*grain);
		float wear = 1.0-smoothstep(3.0,12.0,distance(point,home));
		if (wear > 0.0) {
			float patches = smoothstep(-0.5,0.8,sin(point.x*0.83)+sin(point.z*1.13));
			surface_color = mix(surface_color,sample_surface(worn_snow,point/4.0,w)*vec3(0.55,0.60,0.64),wear*patches*0.26);
		}
		float steep = 1.0-abs(dot(n,normalize(point)));
		surface_color = mix(surface_color,vec3(0.26,0.31,0.37),UV2.y*smoothstep(0.06,0.36,steep));
		surface_color += bank*vec3(0.025,0.035,0.04);
		bump = relief(snow_normal,point/2.0,w,n)*0.6;
	}
	if (frozen > 0.0) {
		vec3 ice_uv = point/3.0+0.18*sin(point.zxy*0.57);
		vec3 cracks = sample_surface(ice,ice_uv,w);
		vec3 lake = mix(vec3(0.16,0.28,0.37),vec3(0.37,0.49,0.56),dot(cracks,vec3(0.30,0.59,0.11)));
		surface_color = mix(surface_color,lake,frozen);
		bump = mix(bump,relief(ice_normal,ice_uv,w,n)*0.20,frozen);
	}
	ALBEDO = surface_color;
	NORMAL = normalize(NORMAL + mat3(VIEW_MATRIX)*mat3(MODEL_MATRIX)*bump);
	ROUGHNESS = mix(0.96,0.32,frozen);
	SPECULAR = mix(0.08,0.38,frozen);
}
