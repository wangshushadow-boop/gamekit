import {Vector3} from '../../vendor/three.module.js';
import {createSegmentQuery} from './segment-query.mjs';

// 同步球面运动执行器：仅计算实际运动，不拥有玩法规则或渲染节点。
// 使用 Three.js 向量和已有球面足迹查询；距离单位米，p/f 为单位径向/切向。
export function createMotionProvider(){
    const query=createSegmentQuery(),segment=new Float64Array(6),center=new Vector3(),inward=new Vector3(),cross=new Vector3();
    const angles=[Math.PI/6,-Math.PI/6,Math.PI/3,-Math.PI/3,Math.PI/2,-Math.PI/2,2*Math.PI/3,-2*Math.PI/3];
    const pose=()=>({p:new Vector3(),f:new Vector3()});
    const current=pose(),next=pose(),probe=pose(),candidate=pose(),tangent=pose();
    const copy=(out,from)=>{out.p.copy(from.p);out.f.copy(from.f);return out;};
    const turn=(a,angle)=>{cross.crossVectors(a.f,a.p);a.f.multiplyScalar(Math.cos(angle)).addScaledVector(cross,Math.sin(angle)).normalize();};
    const oldP=new Vector3(),oldF=new Vector3();
    const advance=(a,angle)=>{
        oldP.copy(a.p);oldF.copy(a.f);
        a.p.multiplyScalar(Math.cos(angle)).addScaledVector(oldF,Math.sin(angle)).normalize();
        a.f.multiplyScalar(Math.cos(angle)).addScaledVector(oldP,-Math.sin(angle)).normalize();
    };
    function clear(a,b,q,shapes,count){
        a.p.toArray(segment,0);b.p.toArray(segment,3);
        for(let i=0;i<6;i++)segment[i]*=q.radius_m;
        return query(segment,shapes,count,q.radius_m,q.clearance_m,1)===0;
    }
    function slide(a,b,step,q,shapes,count){
        for(let i=0;i<count;i++){
            const s=shapes.subarray(i*4,i*4+4);
            center.fromArray(s).divideScalar(q.radius_m);
            const reach=(s[3]+q.clearance_m+Math.abs(step))/q.radius_m;
            if(a.p.distanceToSquared(center)>reach*reach||clear(a,b,q,s,1))continue;
            inward.copy(center).addScaledVector(a.p,-center.dot(a.p)).normalize();
            if(inward.lengthSq()<.5)return false;
            tangent.p.copy(a.p);tangent.f.copy(inward);turn(tangent,Math.PI/2);
            const side=a.f.dot(tangent.f);
            if(Math.abs(side)<1e-6)return false;
            const heading=Math.atan2(-a.f.dot(inward),side);
            advance(tangent,step*side/q.radius_m);
            if(!clear(a,tangent,q,shapes,count))return false;
            turn(tangent,heading);copy(b,tangent);return true;
        }
        return false;
    }
    function surface(q,shapes,count){
        if(![...q.p,...q.f,q.distance_m,q.radius_m,q.clearance_m].every(Number.isFinite)||
            q.radius_m<=0||q.clearance_m<=0||!Number.isInteger(count)||count<0||shapes.length!==count*4)
            throw Error('无效球面运动请求');
        current.p.fromArray(q.p).normalize();current.f.fromArray(q.f).normalize();
        if(current.p.lengthSq()<.5||current.f.lengthSq()<.5)throw Error('无效球面位姿');
        let remaining=q.distance_m;
        const maxStep=Math.min(.08,q.clearance_m*.5);
        while(Math.abs(remaining)>1e-9){
            const step=Math.max(-maxStep,Math.min(maxStep,remaining));
            advance(copy(next,current),step/q.radius_m);
            const direct=clear(current,next,q,shapes,count);
            if(q.avoid&&step>0){
                const look=Math.max(step,q.clearance_m*2);
                advance(copy(probe,current),look/q.radius_m);
                if(!direct||!clear(current,probe,q,shapes,count)){
                    let found=false;
                    for(const angle of angles){
                        turn(copy(candidate,current),angle);
                        advance(copy(probe,candidate),look/q.radius_m);
                        if(!clear(current,probe,q,shapes,count))continue;
                        advance(candidate,step/q.radius_m);
                        if(!clear(current,candidate,q,shapes,count))continue;
                        copy(next,candidate);found=true;break;
                    }
                    if(!found&&!direct)break;
                }
            }else if(!direct&&(!q.slide||!slide(current,next,step,q,shapes,count)))break;
            copy(current,next);remaining-=step;
        }
        current.f.addScaledVector(current.p,-current.p.dot(current.f)).normalize();
        return {p:current.p.toArray(),f:current.f.toArray(),blocked:Math.abs(remaining)>1e-9};
    }
    function vertical(height,speed,gravity,dt){
        if(![height,speed,gravity,dt].every(Number.isFinite)||height<0||gravity<0||dt<0)
            throw Error('无效径向运动请求');
        const h=Math.max(0,height+speed*dt-.5*gravity*dt*dt);
        return [h,h>0?speed-gravity*dt:0];
    }
    return {surface,vertical};
}
