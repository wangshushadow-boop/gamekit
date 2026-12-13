import * as T from '../vendor/three.module.js';

// 小范围天气粒子只负责表现；风速、温度与天气类别均由 C++ 快照提供。
export function createWeatherView(scene){
    const count=240,coords=new Float32Array(count*3);
    const reset=i=>{coords[i]=(Math.random()-.5)*18;coords[i+1]=Math.random()*12;coords[i+2]=(Math.random()-.5)*18;};
    for(let i=0;i<coords.length;i+=3)reset(i);
    const geometry=new T.BufferGeometry();geometry.setAttribute('position',new T.BufferAttribute(coords,3));
    const material=new T.PointsMaterial({color:0xc7e7f7,size:.10,transparent:true,opacity:.65,depthWrite:false});
    const particles=new T.Points(geometry,material),group=new T.Group();particles.frustumCulled=false;group.add(particles);scene.add(group);
    const fog=new T.FogExp2(0xbacbd0,.035);
    return (state,dt,radius,opacity=1)=>{
        const type=state.planet.weather,wind=state.climate?.wind_mps||0;
        const up=new T.Vector3(...state.player.p),front=new T.Vector3(...state.player.f);
        group.position.copy(up).multiplyScalar(radius);
        group.quaternion.setFromRotationMatrix(new T.Matrix4().makeBasis(front.clone().cross(up),up,front.negate()));
        group.visible=opacity>.002&&[1,2,3,5].includes(type);
        material.opacity=.65*opacity;
        if(opacity>.002&&(type===4||type===2||type===5)){fog.color.setHex(type===2?0xd6bd91:0xa8c3d0);fog.density=(type===4?.055:.026)*opacity;scene.fog=fog;}else scene.fog=null;
        if(!group.visible)return;
        material.color.setHex(type===2?0xe5bf86:type===3?0xffffff:0xafd6ef);
        material.size=type===3?.12:type===2?.09:.065;
        const fall=type===3?1.1:type===2?.25:9;
        for(let i=0;i<coords.length;i+=3){coords[i]+=wind*.3*dt;coords[i+1]-=fall*dt;
            if(coords[i]>9)coords[i]-=18;if(coords[i+1]<0){reset(i);coords[i+1]=12;}}
        geometry.attributes.position.needsUpdate=true;
    };
}
