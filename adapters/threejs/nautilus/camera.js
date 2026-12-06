import * as T from '../vendor/three.module.js';
import {clamp,dampDistance,fitDistance,parseCameraConfig,viewLOD} from './planet-lod.mjs';

export async function loadCameraConfig(){
    const response=await fetch(new URL('./config/camera.yaml',import.meta.url));
    if(!response.ok)throw Error('相机配置未发布');
    return parseCameraConfig(await response.text());
}

// 单一连续相机：缩放只修改目标距离，焦点从人物平滑移向当前星球中心。
export function createOrbitCamera(canvas,camera,config,extent,radius,initialPlayer){
    const c=config.camera,initialDistance=Math.hypot(4.4,8.9);
    const previousUp=new T.Vector3(...initialPlayer.p),forward=new T.Vector3(...initialPlayer.f);
    const surfaceRotation=new T.Quaternion();
    const orbit={yaw:0,pitch:Math.atan2(4.4,8.9),distance:initialDistance,targetDistance:initialDistance,maxDistance:c.max_distance};
    const lifetime=new AbortController();
    const options={signal:lifetime.signal};
    let drag=null;
    function rotate(dx,dy){orbit.yaw-=dx*.006;orbit.pitch=clamp(orbit.pitch+dy*.005,c.min_pitch,c.max_pitch);}
    // 触屏仍允许单指环视；鼠标锁定及相对位移由 input/mouse.js 统一处理。
    canvas.addEventListener('pointerdown',e=>{
        if(drag||e.pointerType==='mouse')return;
        e.preventDefault();drag={id:e.pointerId,x:e.clientX,y:e.clientY};canvas.setPointerCapture(e.pointerId);
    },options);
    canvas.addEventListener('pointermove',e=>{
        if(drag?.id!==e.pointerId)return;
        rotate(e.clientX-drag.x,e.clientY-drag.y);drag.x=e.clientX;drag.y=e.clientY;
    },options);
    canvas.addEventListener('lostpointercapture',e=>{if(drag?.id===e.pointerId)drag=null;},options);
    canvas.addEventListener('wheel',e=>{
        e.preventDefault();const unit=e.deltaMode===1?16:e.deltaMode===2?canvas.clientHeight:1;
        orbit.targetDistance=clamp(orbit.targetDistance*Math.exp(clamp(e.deltaY*unit*c.zoom_speed,-4,4)),c.min_distance,orbit.maxDistance);
    },{...options,passive:false});
    let overviewDistance=c.max_distance;
    function resize(aspect,newExtent=extent){
        extent=newExtent;
        orbit.pitch=clamp(orbit.pitch,c.min_pitch,c.max_pitch);
        // max_distance 为默认上限；超大配置/窄屏时至少允许完整目录入镜。
        overviewDistance=Math.max(c.min_distance,fitDistance(extent,camera.fov,aspect,c.fit_margin));
        orbit.maxDistance=Math.max(c.max_distance,overviewDistance);
        orbit.targetDistance=clamp(orbit.targetDistance,c.min_distance,orbit.maxDistance);
    }
    function update(player,surfaceRadius,height,stance,dt){
        orbit.distance=dampDistance(orbit.distance,orbit.targetDistance,dt,c.damping);
        const lod=viewLOD(orbit.distance,config),up=new T.Vector3(...player.p);
        surfaceRotation.setFromUnitVectors(previousUp,up);
        forward.applyQuaternion(surfaceRotation).projectOnPlane(up).normalize();previousUp.copy(up);
        const heading=forward.clone().applyAxisAngle(up,orbit.yaw);
        const playerTarget=up.clone().multiplyScalar(surfaceRadius+height+(stance==='crouch'?.6:1));
        const target=playerTarget.clone().multiplyScalar(1-lod.focus);
        camera.position.copy(target).addScaledVector(up,orbit.distance*Math.sin(orbit.pitch))
            .addScaledVector(heading,-orbit.distance*Math.cos(orbit.pitch));
        // 焦点过渡期间保护镜头不进入当前星球；远裁面覆盖真实相对坐标中的所有天体。
        const minRadius=radius+1;
        if(camera.position.length()<minRadius)camera.position.setLength(minRadius);
        const near=Math.max(.08,orbit.distance*.002),far=Math.max(220,camera.position.length()+extent+radius*2);
        if(camera.near!==near||camera.far!==far){camera.near=near;camera.far=far;camera.updateProjectionMatrix();}
        camera.up.copy(up);camera.lookAt(target);camera.updateMatrixWorld(true);
        return {...lod,distance:orbit.distance,up,forward:heading,target,playerTarget};
    }
    resize(Math.max(.01,canvas.clientWidth/Math.max(1,canvas.clientHeight)));
    return {update,resize,rotate,dispose:()=>lifetime.abort(),home:()=>{orbit.targetDistance=clamp(initialDistance,c.min_distance,orbit.maxDistance);},overview:()=>{orbit.targetDistance=overviewDistance;}};
}
