shader_type spatial;
render_mode cull_disabled;

uniform sampler2D powder : source_color, repeat_enable, filter_linear_mipmap_anisotropic;
uniform sampler2D snow_normal : repeat_enable, filter_linear_mipmap_anisotropic;
uniform sampler2D worn_snow : source_color, repeat_enable, filter_linear_mipmap_anisotropic;
uniform sampler2D ice : source_color, repeat_enable, filter_linear_mipmap_anisotropic;
uniform sampler2D ice_normal : repeat_enable, filter_linear_mipmap_anisotropic;
uniform sampler2D fractures : repeat_enable, filter_linear_mipmap_anisotropic;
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
	// 岸边雪舌与风积雪共用米制尺度；偏移只改变外观，湖面和陆地内部保持原分类。
	float drift = sin(dot(point,vec3(0.37,0.18,0.53))+1.6*sin(dot(point,vec3(-0.19,0.31,0.22))));
	float fleck = sin(dot(point,vec3(1.8,-0.8,1.1))+drift);
	float edge = UV2.x + 0.11*drift + 0.035*fleck;
	float frozen = smoothstep(0.46,0.57,edge);
	float bank = smoothstep(0.25,0.46,edge)*(1.0-frozen);
	vec3 surface_color = vec3(0.0);
	vec3 bump = vec3(0.0);
	if (frozen < 1.0) {
		vec3 snow = sample_surface(powder,point/2.0,w);
		float grain = dot(snow,vec3(0.30,0.59,0.11));
		surface_color = mix(vec3(0.49,0.52,0.56),vec3(0.56,0.59,0.63),0.5+0.5*drift)*(0.85+0.15*grain);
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
		vec3 ice_uv = point/3.0+0.12*sin(point.zxy*0.57);
		float frost = sample_surface(ice,ice_uv,w).g;
		// 大片冰的色差来自冰层内部；原贴图只提供近处轻微的气泡与霜花。
		float cloudy = 0.5+0.5*sin(dot(point,vec3(0.09,-0.12,0.15))+1.7*sin(dot(point,vec3(-0.11,0.08,0.06))));
		vec3 lake = mix(vec3(0.29,0.38,0.45),vec3(0.36,0.44,0.49),cloudy);
		lake += frost*vec3(0.023,0.025,0.025);
		vec3 plate_uv = point/79.0 + 0.003*sin(point.zxy*0.72);
		float fracture = sample_surface(fractures,plate_uv,w).r * smoothstep(0.25,0.82,cloudy);
		lake = mix(lake,vec3(0.51,0.59,0.64),fracture*0.74);
		float grazing = pow(1.0-clamp(dot(NORMAL,VIEW),0.0,1.0),3.0);
		lake = mix(lake,vec3(0.66,0.77,0.87),0.35*grazing);
		surface_color = mix(surface_color,lake,frozen);
		bump = mix(bump,relief(ice_normal,ice_uv,w,n)*0.045,frozen);
	}
	ALBEDO = surface_color;
	NORMAL = normalize(NORMAL + mat3(VIEW_MATRIX)*mat3(MODEL_MATRIX)*bump);
	ROUGHNESS = mix(0.96,0.21,frozen);
	SPECULAR = mix(0.08,0.38,frozen);
}
