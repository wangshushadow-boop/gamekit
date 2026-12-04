import * as T from '../vendor/three.module.js';
import {planetLOD,projectedDiameterPx,relativePosition} from './planet-lod.mjs';

// 远处星球仅使用目录风格与 Seed 生成轻量表现；不加载它们的 Game 或地表网格。
const palette=[null,[0x89bd77,0x70aeca,0xd4e5a5],[0xa4d09a,0x438fc5,0xcce8db],
    [0xe7bf88,0xb78d64,0xf4dbac],[0xe7eef7,0x82a8ce,0xffffff]];
const geometry=new T.SphereGeometry(1,16,12);
function sphereMaterial(style,seed){
    const [land,water,accent]=palette[style].map(c=>new T.Color(c));
    return new T.ShaderMaterial({
        uniforms:{land:{value:land},water:{value:water},accent:{value:accent},phase:{value:(seed%10007)*.013},alpha:{value:1}},
        transparent:true,depthWrite:false,
        vertexShader:`
            varying vec3 localNormal;
            varying vec3 viewNormal;
            void main(){
                localNormal=normalize(position);
                viewNormal=normalize(normalMatrix*normal);
                gl_Position=projectionMatrix*modelViewMatrix*vec4(position,1.0);
            }`,
        fragmentShader:`
            uniform vec3 land,water,accent;
            uniform float phase,alpha;
            varying vec3 localNormal,viewNormal;
            void main(){
                vec3 p=normalize(localNormal);
                float n=sin(p.x*6.0+phase)*0.5+sin(p.y*9.0+p.z*4.0-phase)*0.3+cos(p.z*11.0+p.x*3.0+phase)*0.2;
                vec3 color=mix(water,land,smoothstep(-0.14,0.12,n));
                color=mix(color,accent,smoothstep(0.45,0.85,n)*0.48);
                float light=0.40+0.60*max(0.0,dot(normalize(viewNormal),normalize(vec3(-0.45,0.6,1.0))));
                gl_FragColor=vec4(color*light,alpha);
                #include <tonemapping_fragment>
                #include <colorspace_fragment>
            }`
    });
}
function glowTexture(){
    const canvas=document.createElement('canvas');canvas.width=canvas.height=64;
    const ctx=canvas.getContext('2d'),g=ctx.createRadialGradient(32,32,0,32,32,32);
    for(const [p,a] of [[0,1],[.24,1],[.42,.76],[.58,.22],[.83,.045],[1,0]])g.addColorStop(p,'rgba(255,255,255,'+a+')');
    ctx.fillStyle=g;ctx.fillRect(0,0,64,64);
    return new T.CanvasTexture(canvas);
}
export function createUniverseView(scene,rows,currentId,radius,config){
    const origin=rows.find(p=>p.id===currentId);
    if(!origin)throw Error('宇宙目录缺少当前星球');
    const group=new T.Group();group.name='universe-planets';scene.add(group);
    const texture=glowTexture(),entries=[];
    let extent=radius;
    for(const p of rows){
        if(p.id===currentId)continue; // 当前星球由完整地形唯一呈现，不能重复绘制。
        const position=new T.Vector3(...relativePosition(p,origin,config.universe.world_units_per_universe_unit));
        extent=Math.max(extent,position.length()+radius);
        const sphere=new T.Mesh(geometry,sphereMaterial(p.style,p.seed));sphere.position.copy(position);sphere.scale.setScalar(radius);
        const tint=new T.Color(palette[p.style][2]).lerp(new T.Color(0xffffff),.6);
        const glow=new T.Sprite(new T.SpriteMaterial({map:texture,color:tint,transparent:true,depthWrite:false,depthTest:true,fog:false,toneMapped:false}));
        glow.position.copy(position);sphere.userData.planetId=glow.userData.planetId=String(p.id);
        sphere.visible=glow.visible=false;
        group.add(sphere,glow);entries.push({planet:p,id:p.id,position,sphere,glow,diameter:0,depth:0});
    }
    const view=new T.Vector3(),projected=new T.Vector3(),raycaster=new T.Raycaster();
    const pointer=new T.Vector2(),frustum=new T.Frustum(),projection=new T.Matrix4();
    let visible=0,pointCount=0,sphereCount=0;
    function update(camera,height,daylight){
        const focalPx=height*camera.zoom/(2*Math.tan(camera.fov*Math.PI/360));
        frustum.setFromProjectionMatrix(projection.multiplyMatrices(camera.projectionMatrix,camera.matrixWorldInverse));
        visible=pointCount=sphereCount=0;
        for(const e of entries){
            view.copy(e.position).applyMatrix4(camera.matrixWorldInverse);
            e.depth=-view.z;
            // 相机进入其他天体内部时不显示该天体的代理，避免巨大遮挡。
            const valid=e.depth>camera.near&&camera.position.distanceToSquared(e.position)>radius*radius;
            e.diameter=valid?projectedDiameterPx(radius,e.depth,focalPx):0;
            const lod=planetLOD(e.diameter,config);
            e.sphere.visible=valid&&lod.sphere>.002;
            e.sphere.material.uniforms.alpha.value=lod.sphere;
            e.sphere.material.depthWrite=lod.sphere>.998;
            e.glow.visible=valid&&lod.point>.002;
            e.glow.material.opacity=lod.point*(.88+.12*(1-daylight));
            // 光点具有像素下限；其中心永远固定于实际星球的 XYZ 相对坐标。
            const diameter=lod.pointPx*config.universe.halo_scale;
            e.glow.scale.setScalar(valid?diameter*e.depth/focalPx:0);
            if(valid&&frustum.containsPoint(e.position)){visible++;if(e.glow.visible)pointCount++;if(e.sphere.visible)sphereCount++;}
        }
    }
    function pick(clientX,clientY,canvas,camera,terrain){
        const rect=canvas.getBoundingClientRect(),x=clientX-rect.left,y=clientY-rect.top;
        pointer.set(x/rect.width*2-1,1-y/rect.height*2);raycaster.setFromCamera(pointer,camera);
        const terrainHit=raycaster.intersectObject(terrain,false)[0];
        let best=null,bestPixels=Infinity;
        for(const e of entries){
            if(!e.sphere.visible&&!e.glow.visible)continue;
            // 被当前星球挡住的目标不能透过地表点击。
            if(terrainHit&&terrainHit.distance<camera.position.distanceTo(e.position)-radius)continue;
            projected.copy(e.position).project(camera);
            if(projected.z<-1||projected.z>1)continue;
            const dx=(projected.x+1)*rect.width/2-x,dy=(1-projected.y)*rect.height/2-y;
            const pixels=Math.hypot(dx,dy);
            if(pixels<=Math.max(7,e.diameter*.5)&&pixels<bestPixels){best=e.id;bestPixels=pixels;}
        }
        return best;
    }
    function rescale(){
        extent=radius;
        for(const e of entries){
            e.position.fromArray(relativePosition(e.planet,origin,config.universe.world_units_per_universe_unit));
            e.glow.position.copy(e.position);e.sphere.position.copy(e.position);
            extent=Math.max(extent,e.position.length()+radius);
        }
        return extent;
    }
    return {extent,rescale,update,pick,stats:()=>({total:entries.length,visible,points:pointCount,spheres:sphereCount})};
}
