import * as T from '../../vendor/three.module.js';
import {DRACOLoader} from '../../vendor/addons/loaders/DRACOLoader.js';
import {GLTFLoader} from '../../vendor/addons/loaders/GLTFLoader.js';
import {clone} from '../../vendor/addons/utils/SkeletonUtils.js';
import {MeshoptDecoder} from '../../vendor/addons/libs/meshopt_decoder.module.js';

// GLTFLoader 会清理节点名中的点等字符；使用配置名称解析真实骨骼。
const normalized=name=>name.toLowerCase().replace(/[^a-z0-9]/g,'');
function findNode(object,name,boneOnly=false){
    const key=normalized(name);let found=null;
    object.traverse(node=>{if(!found&&(!boneOnly||node.isBone)&&normalized(node.name)===key)found=node;});
    return found;
}
function requireBone(object,name){
    const node=findNode(object,name,true);
    if(!node)throw Error('找不到骨骼 '+name);
    return node;
}
function gripQuaternion(values){
    if(!Array.isArray(values)||values.length!==4||!values.every(Number.isFinite))throw Error('握柄四元数需要 x、y、z、w 四个有限数');
    const peak=Math.max(...values.map(Math.abs));
    if(peak===0)throw Error('握柄四元数不能全为零');
    return new T.Quaternion(...values.map(v=>v/peak)).normalize();
}
function prepareRig(scene,rig,clips){
    if(!rig)return clips;
    requireBone(scene,rig.root_bone);
    const removed=new Set(),meshes=new Set();
    // 内置武器只是可切换的视觉部件，不能与游戏装备同时绘制。
    for(const name of rig.hand_slots)requireBone(scene,name).traverse(node=>{if(node.isMesh)meshes.add(node);});
    for(const name of rig.hidden_nodes){
        const node=findNode(scene,name);
        node?.traverse(child=>{if(child.isMesh)meshes.add(child);});
    }
    for(const mesh of meshes){mesh.traverse(node=>{if(node.name)removed.add(node.name);});mesh.removeFromParent();}
    // 删除仅属于卸下网格的动画轨道，保留骨架与其他姿态。
    return clips.map(clip=>{
        const tracks=clip.tracks.filter(track=>!removed.has(T.PropertyBinding.parseTrackName(track.name).nodeName));
        return tracks.length===clip.tracks.length?clip:new T.AnimationClip(clip.name,clip.duration,tracks,clip.blendMode);
    });
}
// 一个模型只加载一次；每个角色复制骨骼，静态装饰共享几何体及材质。
export async function loadArt(url){
    const response=await fetch(url);if(!response.ok)throw Error('美术资源清单未构建');
    const draco=new DRACOLoader().setDecoderPath(new URL('../../vendor/addons/libs/draco/',import.meta.url).href);
    const catalog=await response.json(),loader=new GLTFLoader().setMeshoptDecoder(MeshoptDecoder).setDRACOLoader(draco);
    const templates=new Map(),failed=[];
    await Promise.all(catalog.models.map(async item=>{
        try{
            const gltf=await loader.loadAsync(new URL(item.file,url).href);
            const clips=prepareRig(gltf.scene,item.rig,gltf.animations);
            gltf.scene.updateMatrixWorld(true);
            const bounds=new T.Box3().setFromObject(gltf.scene);
            const size=bounds.getSize(new T.Vector3()),center=bounds.getCenter(new T.Vector3());
            if(!Number.isFinite(size.y)||size.y<=0)throw Error('模型边界无效');
            // 将模型统一为 Y-up、地面原点与游戏米制高度；不改变业务碰撞。
            const root=new T.Group(),motion=new T.Group(),pivot=new T.Group();
            root.add(motion);motion.add(pivot);pivot.add(gltf.scene);
            // 有骨骼的角色按根骨骼水平位置对齐，不能用不对称的整体包围盒确定转轴。
            const anchor=item.rig?requireBone(gltf.scene,item.rig.root_bone).getWorldPosition(new T.Vector3()):center;
            gltf.scene.position.sub(new T.Vector3(anchor.x,bounds.min.y,anchor.z));
            pivot.scale.setScalar(item.height/size.y);pivot.rotation.y=item.rotation;
            templates.set(item.id,{root,clips,rig:item.rig,sizeY:size.y,instances:new Set()});
        }catch(error){failed.push(item.id);console.warn('美术资源加载失败',item.id,item.asset_id,String(error));}
    }));
    draco.dispose();
    function model(id){
        const template=templates.get(id);if(!template)return null;
        const instance=clone(template.root);template.instances.add(new WeakRef(instance));return instance;
    }
    function actor(id){
        const template=templates.get(id);if(!template)return null;
        const object=model(id),mixer=new T.AnimationMixer(object);
        const clips=template.clips,rig=template.rig,motion=object.children[0];
        const rootBone=rig?requireBone(object,rig.root_bone):null;
        const position=new T.Vector3(),scale=new T.Vector3();
        let current=null,held=null;
        function pinRoot(){
            if(!rootBone)return;
            // 消除动画的水平 root motion，保留髋部姿势和竖直起伏；C++ 是唯一位移来源。
            motion.position.x=motion.position.z=0;
            object.worldToLocal(rootBone.getWorldPosition(position));
            motion.position.x=-position.x;motion.position.z=-position.z;
        }
        function equipMainHand(item){
            if(!rig)throw Error('模型未配置主手挂点');
            const socket=requireBone(object,rig.main_hand);
            if(held)held.removeFromParent();
            held=item;if(!item)return null;
            // 将装备的米制几何换算为已归一化骨架的局部单位。
            socket.getWorldScale(scale);object.getWorldScale(position);
            const sx=position.x/Math.max(scale.x,1e-8),sy=position.y/Math.max(scale.y,1e-8),sz=position.z/Math.max(scale.z,1e-8);
            item.scale.set(sx,sy,sz);
            item.position.set(rig.grip_offset_m[0]*sx,rig.grip_offset_m[1]*sy,rig.grip_offset_m[2]*sz);
            item.quaternion.copy(gripQuaternion(rig.grip_quaternion));
            socket.add(item);return item;
        }
        pinRoot();
        function sample(name,phase){
            const key=String(name).toLowerCase();
            const wanted=clips.find(c=>c.name.toLowerCase()===key)||clips.find(c=>c.name.toLowerCase()===key.replace(/_loop$/,''));
            if(!wanted||!Number.isFinite(phase))return false;
            mixer.stopAllAction();
            const action=mixer.clipAction(wanted);
            action.reset().setLoop(T.LoopOnce,1);action.clampWhenFinished=true;
            action.play();action.paused=true;action.time=Math.max(0,Math.min(1,phase))*wanted.duration;
            mixer.update(0);pinRoot();object.updateMatrixWorld(true);current=action;
            return true;
        }
        function play(names,dt,phase=null,backwards=false){
            if(phase!==null)return names.some(name=>sample(name,phase));
            const wanted=names.map(n=>clips.find(c=>c.name.toLowerCase()===n)||clips.find(c=>c.name.toLowerCase().includes(n))).find(Boolean)||clips[0];
            if(wanted){
                const next=mixer.clipAction(wanted);
                if(next!==current){
                    if(phase===null)current?.fadeOut(.12);else mixer.stopAllAction();
                    next.reset().setLoop(phase===null?T.LoopRepeat:T.LoopOnce,phase===null?Infinity:1);
                    next.clampWhenFinished=phase!==null;
                    if(phase===null)next.fadeIn(.12);
                    next.play();current=next;
                }
                next.paused=false;next.enabled=true;next.timeScale=backwards?-1:1;
                next.setLoop(T.LoopRepeat,Infinity);next.clampWhenFinished=false;
                if(phase!==null){
                    // 根骨骼水平位移由 pinRoot 消除，姿态按 C++ 阶段采样。
                    next.paused=true;next.time=Math.max(0,Math.min(1,phase))*wanted.duration;
                }
            }
            mixer.update(Math.max(0,Math.min(dt,.1)));
            pinRoot();
        }
        return {object,play,sample,equipMainHand};
    }
    function applyPresentation(bindings){
        // 单个模型加载失败时，该角色继续使用占位图形，其余模型仍可更新。
        const loaded=Object.entries(bindings).filter(([id])=>!failed.includes(id));
        const orientations=new Map();
        for(const [id,row] of loaded){
            if(!templates.has(id)||!Number.isFinite(row.height_m)||row.height_m<=0||!Number.isFinite(row.rotation_rad))throw Error('模型或表现尺寸无效 '+id);
            if(row.rig){
                if(!templates.get(id).rig)throw Error('模型缺少骨架 '+id);
                const offset=row.rig.grip_offset_m;
                if(!Array.isArray(offset)||offset.length!==3||!offset.every(Number.isFinite))throw Error('握点坐标无效');
                orientations.set(id,gripQuaternion(row.rig.grip_quaternion));
            }
        }
        for(const [id,row] of loaded){
            const t=templates.get(id);
            function resize(root){
                const pivot=root.children[0].children[0];
                pivot.scale.setScalar(row.height_m/t.sizeY);pivot.rotation.y=row.rotation_rad;
            }
            resize(t.root);
            if(row.rig)Object.assign(t.rig,{grip_offset_m:row.rig.grip_offset_m,grip_quaternion:row.rig.grip_quaternion});
            for(const ref of t.instances){
                const instance=ref.deref();
                if(!instance){t.instances.delete(ref);continue;}
                resize(instance);
                if(!row.rig)continue;
                const tool=instance.getObjectByName('main-hand-tool');
                if(tool?.parent){
                    instance.updateMatrixWorld(true);
                    const scale=instance.getWorldScale(new T.Vector3()).divide(tool.parent.getWorldScale(new T.Vector3()));
                    tool.scale.copy(scale);tool.position.fromArray(row.rig.grip_offset_m).multiply(scale);
                    tool.quaternion.copy(orientations.get(id));
                }
            }
        }
    }
    return {model,actor,applyPresentation,count:templates.size,total:catalog.models.length,failed};
}
