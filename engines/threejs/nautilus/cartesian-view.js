import * as T from '../vendor/three.module.js';

// 非地表使用实例局部米制坐标。玩家离场时移除显示对象，跨实例时释放整张视图。
export function createCartesianView(canvas,kind){
    const renderer=new T.WebGLRenderer({canvas,antialias:true,alpha:true});
    renderer.setPixelRatio(Math.min(devicePixelRatio,2));
    const scene=new T.Scene(), camera=new T.PerspectiveCamera(60,1,.1,150);
    scene.background=new T.Color([0,0x101f34,0x32261c,0x211725][kind]);
    const grid=new T.GridHelper(48,24,0x758898,0x435565);
    scene.add(grid);
    const shape=new T.CapsuleGeometry(.36,.98,6,16);
    const own=new T.MeshBasicMaterial({color:0xffd789});
    const other=new T.MeshBasicMaterial({color:0x73e8cd});
    const actors=new Map();
    function draw(state,dt){
        if(camera.aspect!==canvas.clientWidth/canvas.clientHeight||canvas.clientWidth!==renderer.getSize(new T.Vector2()).x){
            renderer.setSize(canvas.clientWidth,canvas.clientHeight,false);
            camera.aspect=canvas.clientWidth/canvas.clientHeight;
            camera.updateProjectionMatrix();
        }
        const visible=new Set();
        for(const [id,p] of state.residents){
            visible.add(id);
            const target=new T.Vector3(...p);
            target.y+=.85;
            let body=actors.get(id);
            if(!body){
                body=new T.Mesh(shape,id===state.self?own:other);
                actors.set(id,body);
                scene.add(body);
                body.position.copy(target);
            }
            body.position.lerp(target,1-Math.exp(-dt*22));
        }
        for(const [id,actor] of actors)if(!visible.has(id)){scene.remove(actor);actors.delete(id);}
        const center=actors.get(state.self).position;
        grid.position.set(Math.floor(center.x/8)*8,Math.floor((center.y-.85)/4)*4,Math.floor(center.z/8)*8);
        camera.position.copy(center).add(new T.Vector3(0,10,11));
        camera.lookAt(center);
        renderer.render(scene,camera);
    }
    draw.dispose=()=>{
        shape.dispose();own.dispose();other.dispose();grid.dispose();renderer.dispose();
    };
    return draw;
}
