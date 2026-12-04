import * as T from '../../vendor/three.module.js';
import {attachTool} from '../character-visual.js';

// 独立离屏预览：装备变化或左键拖动时重绘，不修改世界角色、相机与存档。
export function createCharacterPreview(art,portrait,figure){
    let renderer,actor,gear;
    try{
        actor=art?.actor('player');
        if(!actor)return {update:()=>{}};
        // 世界 LOD 会修改材质透明度；预览独立材质，不随世界淡出。
        actor.object.traverse(o=>{
            if(o.isMesh)o.material=Array.isArray(o.material)?o.material.map(m=>m.clone()):o.material.clone();
        });
        gear=attachTool(actor);
        actor.play(['idle_loop'],.02);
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
        let yaw=0,previous=null,pointer=null,lastX=0,frame=0;
        const baseYaw=actor.object.rotation.y;
        const sensitivity=.012; // 水平拖动每像素的旋转弧度
        function drawFigure(){
            actor.object.rotation.y=baseYaw+yaw;
            draw(figure,.83,.96);
            figure.dataset.previewYaw=String(yaw);
        }
        function drawPortrait(){
            // 同一个离屏模型绘制头像时始终保持正面，之后恢复预览角度。
            actor.object.rotation.y=baseYaw;
            draw(portrait,1.28,.51);
            actor.object.rotation.y=baseYaw+yaw;
        }
        function schedule(){
            if(!frame)frame=requestAnimationFrame(()=>{frame=0;drawFigure();});
        }
        function stop(event){
            if(pointer===null||(event&&event.pointerId!==pointer))return;
            const id=pointer;pointer=null;
            if(figure.hasPointerCapture(id))figure.releasePointerCapture(id);
            figure.classList.remove('preview-dragging');
        }
        figure.addEventListener('pointerdown',event=>{
            if(event.button!==0||pointer!==null)return;
            event.preventDefault();
            event.stopPropagation();
            pointer=event.pointerId;lastX=event.clientX;
            figure.setPointerCapture(pointer);
            figure.classList.add('preview-dragging');
        });
        figure.addEventListener('pointermove',event=>{
            if(event.pointerId!==pointer)return;
            if(!(event.buttons&1)){stop(event);return;}
            event.preventDefault();
            yaw=T.MathUtils.euclideanModulo(yaw+(event.clientX-lastX)*sensitivity,Math.PI*2);
            lastX=event.clientX;schedule();
        });
        for(const name of ['pointerup','pointercancel','lostpointercapture'])figure.addEventListener(name,stop);
        window.addEventListener('blur',()=>stop());
        drawPortrait();
        return {update(visuals){
            const key=JSON.stringify(visuals);if(previous===key)return;
            previous=key;gear.update(visuals);drawPortrait();drawFigure();
        }};
    }catch(error){
        renderer?.dispose();console.warn('角色预览不可用',error);
        return {update:()=>{}};
    }
}
