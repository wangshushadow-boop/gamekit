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
    let drag=null,rotating=false,lastX=0,lastY=0;
    function rotate(dx,dy){orbit.yaw-=dx*.006;orbit.pitch=clamp(orbit.pitch+dy*.005,c.min_pitch,c.max_pitch);}
    function stopMouse(){
        rotating=false;
        if(document.pointerLockElement===canvas)document.exitPointerLock();
    }
    canvas.addEventListener('mousedown',e=>{
        if(e.button!==2)return;
        rotating=true;lastX=e.clientX;lastY=e.clientY;
        try{canvas.requestPointerLock?.()?.catch(()=>{});}catch{}
    });
    window.addEventListener('mousemove',e=>{
        if(!rotating)return;
        if(document.pointerLockElement===canvas)rotate(e.movementX,e.movementY);
        else rotate(e.clientX-lastX,e.clientY-lastY);
        lastX=e.clientX;lastY=e.clientY;
    });
    window.addEventListener('mouseup',e=>{if(e.button===2)stopMouse();});
    window.addEventListener('blur',stopMouse);
    document.addEventListener('pointerlockchange',()=>{
        if(document.pointerLockElement!==canvas)rotating=false;
        else if(!rotating)document.exitPointerLock();
    });
    canvas.addEventListener('pointerdown',e=>{
        if(drag||e.pointerType==='mouse')return;
        e.preventDefault();drag={id:e.pointerId,x:e.clientX,y:e.clientY};canvas.setPointerCapture(e.pointerId);
    });
    canvas.addEventListener('pointermove',e=>{
        if(drag?.id!==e.pointerId)return;
        rotate(e.clientX-drag.x,e.clientY-drag.y);drag.x=e.clientX;drag.y=e.clientY;
    });
    canvas.addEventListener('lostpointercapture',e=>{if(drag?.id===e.pointerId)drag=null;});
    canvas.addEventListener('contextmenu',e=>e.preventDefault());
    canvas.addEventListener('wheel',e=>{
        e.preventDefault();const unit=e.deltaMode===1?16:e.deltaMode===2?canvas.clientHeight:1;
        orbit.targetDistance=clamp(orbit.targetDistance*Math.exp(clamp(e.deltaY*unit*c.zoom_speed,-4,4)),c.min_distance,orbit.maxDistance);
    },{passive:false});
    let overviewDistance=c.max_distance;
    function resize(aspect){
        // max_distance 为默认上限；超大配置/窄屏时至少允许完整目录入镜。
        overviewDistance=Math.max(c.min_distance,fitDistance(extent,camera.fov,aspect,c.fit_margin));
        orbit.maxDistance=Math.max(c.max_distance,overviewDistance);
        orbit.targetDistance=Math.min(orbit.targetDistance,orbit.maxDistance);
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
        return {...lod,distance:orbit.distance,up,forward,target,playerTarget};
    }
    resize(Math.max(.01,canvas.clientWidth/Math.max(1,canvas.clientHeight)));
    return {update,resize,home:()=>{orbit.targetDistance=initialDistance;},overview:()=>{orbit.targetDistance=overviewDistance;}};
}
