shader_type spatial;
render_mode unshaded, cull_back, depth_prepass_alpha;
uniform float strength = 1.;
uniform float variation = 0.;
uniform float daylight = 1.;
uniform bool curtain = false;
uniform vec4 tint : source_color = vec4(1.);
varying vec3 local_pos;
varying vec3 ray;
float hash3(vec3 p) {
	p=fract(p*.1031);
	p+=dot(p,p.yzx+33.33);
	return fract((p.x+p.y)*p.z);
}
float noise3(vec3 p) {
	vec3 i=floor(p), f=fract(p);
	f=f*f*(3.-2.*f);
	return mix(mix(mix(hash3(i),hash3(i+vec3(1,0,0)),f.x),mix(hash3(i+vec3(0,1,0)),hash3(i+vec3(1,1,0)),f.x),f.y),
		mix(mix(hash3(i+vec3(0,0,1)),hash3(i+vec3(1,0,1)),f.x),mix(hash3(i+vec3(0,1,1)),hash3(i+vec3(1)),f.x),f.y),f.z);
}
void vertex() { local_pos=VERTEX; ray=VERTEX-inverse(MODELVIEW_MATRIX)[3].xyz; }
void fragment() {
	vec3 p=local_pos*2.;
	vec3 dir=normalize(ray);
	float path=max(0.,-2.*dot(p,dir));
	float sum=0.;
	float light=0.;
	for(int i=0;i<8;i++){
		vec3 q=p+dir*(path*(float(i)+.5)/8.);
		vec3 coord=q*vec3(3.,1.6,3.)+variation;
		float grain=.70*noise3(coord)+.30*noise3(coord*2.63);
		float density=smoothstep(.06,.49,1.-dot(q,q)+(grain-.57)*1.65);
		sum+=density;
		light+=density*(.55+.29*q.y+.25*grain);
	}
	float optical_depth=sum*path/8.;
	float opacity=1.-exp(-optical_depth*(curtain?.37:2.7));
	float shade=clamp(light/max(sum,.001),.38,.95);
	// 白云仅保留柔和的体积明暗，降水幕沿用各自的浓淡。
	ALBEDO=tint.rgb*(curtain ? mix(.16,.94,daylight)*shade : mix(.16,1.,daylight)*mix(.84,1.,shade));
	ALPHA=opacity*strength;
}
