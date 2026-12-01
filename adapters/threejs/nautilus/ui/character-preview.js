import * as T from '../../vendor/three.module.js';
import {attachTool,setToolAppearance} from '../character-visual.js';

// 同一个额外离屏渲染器生成头像和装备预览，仅在初次或装备变化时刷新。
export function createCharacterPreview(art,portrait,figure){
    let renderer,actor,head;
    try{
        actor=art?.actor('player');
        if(!actor)return {update:()=>{}};
        // 世界 LOD 会修改材质透明度；预览独立材质，不随世界淡出。
        actor.object.traverse(o=>{
            if(o.isMesh)o.material=Array.isArray(o.material)?o.material.map(m=>m.clone()):o.material.clone();
        });
        head=attachTool(actor).head;
        actor.play(['idle'],.02);
        renderer=new T.WebGLRenderer({alpha:true,antialias:true});
        renderer.setPixelRatio(1);renderer.setClearColor(0,0);
        renderer.toneMapping=T.ACESFilmicToneMapping;renderer.toneMappingExposure=1.2;
        const scene=new T.Scene();
        scene.add(actor.object,new T.HemisphereLight(0xfff4dc,0xd6e0cf,2.5));
        const light=new T.DirectionalLight(0xffecd3,2.3);light.position.set(-3,4,-5);scene.add(light);
        const camera=new T.OrthographicCamera(-1,1,1,-1,.1,20);
        function draw(canvas,centerY,half){
            const aspect=canvas.width/canvas.height;
            camera.left=-half*aspect;camera.right=half*aspect;camera.top=half;camera.bottom=-half;
            camera.position.set(0,centerY,-4);camera.lookAt(0,centerY,0);camera.updateProjectionMatrix();
            renderer.setSize(canvas.width,canvas.height,false);renderer.render(scene,camera);
            const ctx=canvas.getContext('2d');ctx.clearRect(0,0,canvas.width,canvas.height);ctx.drawImage(renderer.domElement,0,0);
            canvas.dataset.rendered='true';
        }
        draw(portrait,1.28,.51);
        let previous=null;
        return {update(steel){
            if(previous===steel)return;
            previous=steel;setToolAppearance(head,steel);draw(figure,.83,1.02);
        }};
    }catch(error){
        renderer?.dispose();console.warn('角色预览不可用',error);
        return {update:()=>{}};
    }
}
