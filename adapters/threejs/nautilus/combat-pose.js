import * as T from '../vendor/three.module.js';
import {attachTool} from './character-visual.js';

// 隐藏骨架独立于场景、渲染帧及动画 LOD；同型角色串行复用。
// C++ 请求包含精确地面原点、朝向、动作名与归一化相位，不读取可见模型。
export function createCombatPoseSampler(art){
    const actor=art?.actor('player');
    if(!actor)throw Error('战斗骨骼资源缺失，不能启用几何战斗');
    const gear=attachTool(actor),root=new T.Group();root.add(actor.object);
    const x=new T.Vector3(),y=new T.Vector3(),z=new T.Vector3(),origin=new T.Vector3();
    const basis=new T.Matrix4();
    const hands={};
    actor.object.traverse(node=>{
        if(node.isBone)hands[node.name.toLowerCase().replace(/[^a-z]/g,'')]=node;
    });
    return q=>{
        const unarmed=q.gear===0xffffffff;
        if(q.kind!==0||(!q.visual&&!unarmed))throw Error('未注册战斗骨骼或装备表现');
        const up=new T.Vector3(...q.origin).normalize(),front=new T.Vector3(...q.forward).projectOnPlane(up).normalize();
        if(front.lengthSq()<.5)throw Error('无效角色朝向');
        root.position.set(...q.origin);
        root.quaternion.setFromRotationMatrix(basis.makeBasis(front.clone().cross(up),up,front.clone().negate()));
        gear.update(unarmed?[]:[q.visual]);
        if(!actor.sample(q.animation,q.phase))throw Error('缺少战斗动画：'+q.animation);
        if(unarmed){
            root.updateMatrixWorld(true);
            hands.handr.getWorldPosition(origin);
            if(q.socket===1)origin.lerp(hands.handl.getWorldPosition(x),.5);
            root.matrixWorld.extractBasis(x,y,z);
            return [origin.toArray(),x.toArray(),y.toArray(),z.toArray()];
        }
        const socket=gear.socketFor(q.visual,q.socket);
        if(!socket)throw Error('缺少实际装备挂点：'+q.visual);
        root.updateMatrixWorld(true);
        socket.matrixWorld.extractBasis(x,y,z);
        origin.setFromMatrixPosition(socket.matrixWorld);
        return [origin.toArray(),x.toArray(),y.toArray(),z.toArray()];
    };
}
