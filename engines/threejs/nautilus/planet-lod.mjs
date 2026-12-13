// 纯数值函数；原生业务坐标不受显示比例、相机或屏幕大小影响。
export const clamp=(n,lo,hi)=>Math.max(lo,Math.min(hi,n));
export function smoothstep(lo,hi,x){
    const t=clamp((x-lo)/(hi-lo),0,1);return t*t*(3-2*t);
}
export function dampDistance(current,target,dt,damping){
    // 在对数空间做指数阻尼，近距离与宇宙尺度具有一致响应。
    const next=Math.exp(Math.log(current)+(Math.log(target)-Math.log(current))*(1-Math.exp(-damping*Math.max(0,dt))));
    return Math.abs(Math.log(next/target))<1e-4?target:next;
}
export function projectedDiameterPx(radius,depth,focalPx){
    return depth>0?2*radius*focalPx/depth:0;
}
export function planetLOD(diameterPx,config){
    const sphere=smoothstep(config.lod.sphere_fade_start_px,config.lod.sphere_fade_end_px,diameterPx);
    return {sphere,point:1-sphere,pointPx:clamp(diameterPx,config.universe.point_min_px,config.universe.point_max_px)};
}
export function viewLOD(distance,config){
    const l=config.lod,c=config.camera;
    return {surface:1-smoothstep(l.surface_fade_start,l.surface_fade_end,distance),
        space:smoothstep(l.space_fade_start,l.space_fade_end,distance),
        focus:smoothstep(c.focus_start,c.focus_end,distance)};
}
export function relativePosition(planet,origin,scale){
    // 先减当前星球的整数坐标，再映射到表现空间；不修改目录数据。
    return [(planet.x-origin.x)*scale,(planet.y-origin.y)*scale,(planet.z-origin.z)*scale];
}
export function fitDistance(extent,fovDegrees,aspect,margin){
    // 用较窄的横/纵视角包围整个目录，不依赖轨道朝向。
    const vertical=fovDegrees*Math.PI/360,horizontal=Math.atan(Math.tan(vertical)*aspect);
    return extent/Math.sin(Math.min(vertical,horizontal))*margin;
}
export function parseCameraConfig(text){
    const c=JSON.parse(text.split(/\r?\n/).filter(line=>!line.trimStart().startsWith('#')).join('\n'));
    function fields(value,expected){
        if(!value||typeof value!=='object'||Object.keys(value).length!==expected.length||expected.some(k=>!Object.hasOwn(value,k)))throw Error('相机配置字段不匹配');
    }
    fields(c,['schema_version','camera','universe','lod']);
    fields(c.camera,['min_distance','max_distance','zoom_speed','damping','focus_start','focus_end','min_pitch','max_pitch','fit_margin']);
    fields(c.universe,['world_units_per_universe_unit','point_min_px','point_max_px','halo_scale']);
    fields(c.lod,['surface_fade_start','surface_fade_end','space_fade_start','space_fade_end','sphere_fade_start_px','sphere_fade_end_px']);
    for(const obj of [c.camera,c.universe,c.lod])for(const n of Object.values(obj))if(typeof n!=='number'||!Number.isFinite(n)||n<=0)throw Error('相机配置必须为有限正数');
    const a=c.camera,u=c.universe,l=c.lod;
    if(c.schema_version!==1||a.max_distance<=a.min_distance||a.focus_start>=a.focus_end||a.min_pitch>=a.max_pitch||a.max_pitch>=Math.PI/2||a.fit_margin<1||
        u.point_min_px>u.point_max_px||l.surface_fade_start>=l.surface_fade_end||l.space_fade_start>=l.space_fade_end||l.sphere_fade_start_px>=l.sphere_fade_end_px)throw Error('相机配置范围错误');
    return c;
}
