// 球面位置是单位法向量，朝向是切向量；模拟使用米，角度仅在接口处换算。
export const dot = (a,b) => a.reduce((sum,x,i) => sum+x*b[i],0);
export const cross = (a,b) => [a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0]];
export const mix = (a,u,b,v) => a.map((x,i) => x*u+b[i]*v);
export const unit = v => v.map(x=>x/(Math.hypot(...v)||1));
export const angular = (a,b) => Math.acos(Math.max(-1,Math.min(1,dot(a,b))));
export const toward = (a,b) => unit(mix(b,1,a,-dot(a,b)));
export const origin = () => ({p:[0,1,0], f:[0,0,-1]});

export function turn(actor,angle) {
    actor.f = unit(mix(actor.f,Math.cos(angle),cross(actor.f,actor.p),Math.sin(angle)));
}

export function advance(actor,arc) {
    const {p,f} = actor;
    actor.p = unit(mix(p,Math.cos(arc),f,Math.sin(arc)));
    actor.f = unit(mix(f,Math.cos(arc),p,-Math.sin(arc)));
}

export function place(x,z,radius) {
    const actor=origin();
    actor.f=unit([x,0,z]);
    advance(actor,Math.hypot(x,z)/radius);
    return actor;
}
