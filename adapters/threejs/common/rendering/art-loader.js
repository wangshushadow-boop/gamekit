import * as T from '../../vendor/three.module.js';
import {DRACOLoader} from '../../vendor/addons/loaders/DRACOLoader.js';
import {GLTFLoader} from '../../vendor/addons/loaders/GLTFLoader.js';
import {clone} from '../../vendor/addons/utils/SkeletonUtils.js';
import {MeshoptDecoder} from '../../vendor/addons/libs/meshopt_decoder.module.js';

// 一个模型只加载一次；每个角色复制骨骼，静态装饰共享几何体及材质。
export async function loadArt(url){
    const response=await fetch(url);if(!response.ok)throw Error('美术资源清单未构建');
    const draco=new DRACOLoader().setDecoderPath(new URL('../../vendor/addons/libs/draco/',import.meta.url).href);
    const catalog=await response.json(),loader=new GLTFLoader().setMeshoptDecoder(MeshoptDecoder).setDRACOLoader(draco);
    const templates=new Map(),failed=[];
    await Promise.all(catalog.models.map(async item=>{
        try{
            const gltf=await loader.loadAsync(new URL(item.file,url).href);
            gltf.scene.updateMatrixWorld(true);
            const bounds=new T.Box3().setFromObject(gltf.scene);
            const size=bounds.getSize(new T.Vector3()),center=bounds.getCenter(new T.Vector3());
            if(!Number.isFinite(size.y)||size.y<=0)throw Error('模型边界无效');
            // 将模型统一为 Y-up、地面原点与游戏米制高度；不改变业务碰撞。
            const root=new T.Group(),pivot=new T.Group();root.add(pivot);pivot.add(gltf.scene);
            gltf.scene.position.sub(new T.Vector3(center.x,bounds.min.y,center.z));
            pivot.scale.setScalar(item.height/size.y);pivot.rotation.y=item.rotation;
            templates.set(item.id,{root,clips:gltf.animations});
        }catch(error){failed.push(item.id);console.warn('美术资源加载失败',item.id,item.asset_id,String(error));}
    }));
    draco.dispose();
    function model(id){
        const template=templates.get(id);return template?clone(template.root):null;
    }
    function actor(id){
        const template=templates.get(id);if(!template)return null;
        const object=clone(template.root),mixer=new T.AnimationMixer(object);
        const clips=template.clips;let current=null;
        function play(names,dt){
            const wanted=names.map(n=>clips.find(c=>c.name.toLowerCase()===n)||clips.find(c=>c.name.toLowerCase().includes(n))).find(Boolean)||clips[0];
            if(wanted){const next=mixer.clipAction(wanted);if(next!==current){current?.fadeOut(.12);next.reset().fadeIn(.12).play();current=next;}}
            mixer.update(Math.max(0,Math.min(dt,.1)));
        }
        return {object,play};
    }
    return {model,actor,count:templates.size,total:catalog.models.length,failed};
}
