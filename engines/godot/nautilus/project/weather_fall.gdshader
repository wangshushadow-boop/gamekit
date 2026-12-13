shader_type spatial;
render_mode unshaded, cull_disabled, shadows_disabled;
uniform float seconds;
uniform vec2 footprint;
uniform float fall_height;
uniform float strength;
uniform int kind;
varying float opacity;
float rand(float n){return fract(sin(n)*4375.5453);}
void vertex(){
	float id=float(INSTANCE_ID)+1.;
	float angle=rand(id*3.7)*6.283185;
	vec2 disk=vec2(cos(angle),sin(angle))*sqrt(rand(id*8.9));
	bool snow=kind==3;
	bool dust=kind==2;
	float speed=snow?1.8:(dust?3.:14.);
	float phase=fract(seconds*speed*(.78+.4*rand(id*2.3))/fall_height+rand(id*7.17));
	vec2 drift=vec2(phase*.9,0.);
	if(snow || dust){drift+=vec2(sin(phase*8.+angle),cos(phase*5.+angle))*(dust?.8:.28);}
	vec3 point=vec3(disk.x*footprint.x+drift.x,(1.-phase)*fall_height,disk.y*footprint.y+drift.y);
	vec3 center=(MODELVIEW_MATRIX*vec4(point,1.)).xyz;
	vec3 down=normalize((MODELVIEW_MATRIX*vec4(.08,-1.,0.,0.)).xyz);
	vec3 side=(snow || dust)?vec3(1,0,0):normalize(vec3(-down.y,down.x,.0001));
	float size=.035+.047*rand(id*1.97);
	vec3 vertical=(snow || dust)?vec3(0,1,0)*size:down*.35;
	POSITION=PROJECTION_MATRIX*vec4(center+side*VERTEX.x*((snow || dust)?size:.017)+vertical*VERTEX.y,1.);
	opacity=strength*smoothstep(0.,.08,phase)*(1.-smoothstep(.86,1.,phase));
}
void fragment(){
	float d=length((UV-.5)*2.);
	ALBEDO=kind==2?vec3(.7,.49,.25):(kind==3?vec3(.92,.96,1.):vec3(.62,.78,.9));
	ALPHA=(1.-smoothstep(.2,1.,d))*opacity*(kind==3?.86:.58);
}
