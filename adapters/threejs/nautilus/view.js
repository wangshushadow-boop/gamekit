import * as T from '../vendor/three.module.js';
import {terrainView} from './planet-view.js';
import {createWeatherView} from './weather-view.js';
import {createOrbitCamera} from './camera.js';
import {createUniverseView} from './universe-view.js';
// 仅用于无业务状态的装饰物分布；真实角色/障碍位置来自 C++ 快照。
function decorativePoint(x,z,radius){
    const length=Math.hypot(x,z);
    if(!length)return [0,1,0];
    const arc=length/radius;
    return [x/length*Math.sin(arc),Math.cos(arc),z/length*Math.sin(arc)];
}

const vec=a=>new T.Vector3(...a);
const materials=new Map();
const ball=new T.SphereGeometry(1,16,12);
const cube=new T.BoxGeometry(1,1,1);
const cone=new T.ConeGeometry(1,1,8);

function part(parent,geometry,color,position,scale) {
    if(!materials.has(color))materials.set(color,new T.MeshStandardMaterial({color,roughness:.91}));
    const mesh=new T.Mesh(geometry,materials.get(color));
    mesh.position.set(...position); mesh.scale.set(...scale); parent.add(mesh);
    return mesh;
}
const oval=(g,color,x,y,z,w,h,d)=>part(g,ball,color,[x,y,z],[w,h,d]);
function orient(group,p,f,radius) {
    const up=vec(p).normalize(),front=vec(f).projectOnPlane(up).normalize();
    group.position.copy(up).multiplyScalar(radius);
    group.quaternion.setFromRotationMatrix(new T.Matrix4().makeBasis(front.clone().cross(up),up,front.negate()));
}

function figure(kind){
    const g=new T.Group(), human=kind==='player', rabbit=kind==='rabbit';
    const coat=human?0x27796d:rabbit?0xffe7ce:0xbc7051;
    oval(g,coat,0,.5,0,.42,.48,.38);
    oval(g,human?0xf9c5a3:coat,0,1,0,.49,.43,.43);
    for(const side of [-1,1]){
        oval(g,0x352e3c,side*.17,1.05,-.395,.04,.055,.04);
        oval(g,0xed9c93,side*.29,.96,-.34,.076,.035,.035);
        oval(g,human?0x56454b:coat,side*.23,.15,-.04,.15,.14,.21);
        if(rabbit){
            oval(g,coat,side*.22,1.55,0,.13,.39,.12);
            oval(g,0xefaaa5,side*.22,1.58,-.09,.065,.25,.045);
        }else if(!human){
            part(g,cone,0xffdda6,[side*.29,1.4,-.18],[.13,.42,.15]);
        }
    }
    if(human){
        oval(g,0xe79a4c,0,1.36,0,.59,.09,.49);
        oval(g,0xe7af5d,0,1.43,.02,.41,.21,.38);
        oval(g,0xad6645,0,.65,.35,.28,.3,.16);
        g.tool=oval(g,0xc78852,.46,.65,-.17,.075,.4,.075);
    }else if(!rabbit){
        oval(g,0x637b72,0,.73,.28,.5,.48,.4);
        oval(g,0x97aa87,0,.89,.46,.28,.26,.16);
    }
    return g;
}

export function createView(canvas,island,terrain,art,planets,config) {
    const renderer=new T.WebGLRenderer({canvas,antialias:true,alpha:true});
    renderer.setPixelRatio(Math.min(devicePixelRatio,2));
    const scene=new T.Scene(),camera=new T.PerspectiveCamera(49,1,.08,220);
    renderer.toneMapping=T.ACESFilmicToneMapping;renderer.toneMappingExposure=1.15;
    const renderWeather=createWeatherView(scene);
    const R=island.radius;
    const universe=createUniverseView(scene,planets,island.universe.current_planet_id,R,config);
    const orbit=createOrbitCamera(canvas,camera,config,universe.extent,R,island.player);
    const surface=new T.Group();surface.name='surface-details';scene.add(surface);
    const spaceColor=new T.Color(0x10182c);
    const detailMaterials=new Map();let previousFade=-1;
    const ambient=new T.HemisphereLight(0xfff5de,0xffdcab,2.3);scene.add(ambient);
    const skyDay=new T.Color(0xa8d5ce),skyNight=new T.Color(0x20304c),sky=new T.Color();
    const sun=new T.DirectionalLight(0xffe4ab,2.2);
    scene.add(sun);
    const terrainModel=terrainView(terrain,R,island.planet.style);scene.add(terrainModel.mesh);
    const surfaceRadius=p=>R+terrainModel.sample(p).height;
    const style=island.planet.style;
    const treeColor=style===3?0xa8af68:style===4?0x7f9fa5:0x699f71;
    const treeAccent=style===3?0xc0c580:style===4?0xe4f2f4:0x8bb479;
    const rockColor=style===3?0xbf936e:style===4?0xaac0d3:0x97a899;
    // 按语义 ID 替换占位几何，加载失败仍保留原游戏表现。
    function put(g,id){const object=art?.model(id);if(!object)return false;g.add(object);return true;}
    const treeId=i=>style===3?'dry_tree':style===4?'pine':i%2?'tree':'tree_alt';
    function anchored(p) {
        const g=new T.Group(); surface.add(g);
        const tangent=vec(p).cross(Math.abs(p[1])>.95?new T.Vector3(1,0,0):new T.Vector3(0,1,0)).normalize();
        orient(g,p,tangent.toArray(),surfaceRadius(p)-.025);
        return g;
    }
    function house(p){
        const g=anchored(p);
        g.rotateY(Math.PI);
        if(put(g,'house'))return;
        oval(g,0xc9b88b,0,.03,0,2.1,.15,1.85);
        part(g,cube,0xffe1ad,[0,1.05,0],[2.35,2,1.85]);
        const roof=part(g,new T.ConeGeometry(1,1,4),0xc26349,[0,2.65,0],[2.15,1.65,2]);
        roof.rotation.y=Math.PI/4;
        part(g,cube,0x89766a,[.8,2.85,.3],[.4,1,.42]);
        part(g,cube,0x448a85,[0,.72,-.96],[.68,1.38,.12]);
        for(const x of [-.78,.78])part(g,cube,0xfbb849,[x,1.27,-.96],[.48,.52,.13]);
        part(g,cube,0x876044,[0,1.51,-1.08],[.94,.12,.45]);
        for(const x of [-.78,.78]){
            part(g,cube,0xf8e7b3,[x,1.27,-1.04],[.06,.53,.05]);
            part(g,cube,0x987655,[x,.96,-1.05],[.64,.09,.26]);
        }
    }
    house(island.home);
    // 桌椅是静态家园装饰，摆放在原住宅附近，不改变碰撞或背包状态。
    put(anchored(decorativePoint(-5,-3.2,R)),'table');
    put(anchored(decorativePoint(-5.7,-3.2,R)),'chair');
    for(let i=0;i<6;i++){
        const tile=anchored(decorativePoint(-2.8+i*.48,-.7+i*.17,R));
        oval(tile,0xd9c7a0,0,.035,0,.34,.07,.25);
    }
    const ship=anchored(decorativePoint(4,2,R));put(ship,'ship');
    // 固定分布让地标在重载后保持原位，家门口留出果丛与行走空间。
    for(let i=0;i<290;i++){
        const y=1-2*(i+.5)/290, a=i*2.399963+(island.planet.seed%360)*Math.PI/180, w=Math.sqrt(1-y*y);
        const p=[Math.cos(a)*w,y,Math.sin(a)*w];
        if(y>.966)continue;
        if(style===3&&i%3!==0)continue;
        const type=terrainModel.sample(p).surface;if(type===1||type===2)continue;
        const g=anchored(p);
        if(i%4===0||type===3){
            if(!put(g,'rock'))oval(g,rockColor,0,.5,0,1.2,.75,.94);
        }else if(!put(g,treeId(i))){
            const h=1+(i%5)*.15;
            oval(g,0x96684b,0,h,0,.23,h,.23);
            oval(g,i%3?treeColor:treeAccent,0,2*h,0,1.12,h,1.12);
            oval(g,treeAccent,.55,1.85*h,.15,.75,.77,.7);
        }
    }
    const rock=anchored(island.rock);
    if(!put(rock,'rock'))oval(rock,0x889e97,0,.55,0,1.1,.9,.92);
    // 静态建筑和树冠遮在镜头与人物之间时暂时隐去，移开视线后恢复。
    scene.updateMatrixWorld(true);
    const scenery=surface.children.filter(g=>g.isGroup).map(group=>({
        group,bounds:new T.Box3().setFromObject(group)
    }));
    const sight=new T.Ray(),intersection=new T.Vector3();
    for(let i=0;i<55;i++){
        const p=decorativePoint(Math.sin(i*17)*((i%12)+2),Math.cos(i*12)*((i%14)+2),R);
        if([1,2].includes(terrainModel.sample(p).surface))continue;
        const g=anchored(p);
        if(!put(g,'flower')){oval(g,0x749b57,0,.1,0,.035,.12,.035);oval(g,i%2?0xffede0:0xffc563,0,.23,0,.11,.065,.11);}
    }
    // 鱼仅是水域装饰，不创建逻辑鱼类或钓鱼玩法。
    if(art&&style===2){
        const fish=[];
        for(let y=12;y<terrain.height-12&&fish.length<8;y+=5)for(let x=0;x<terrain.width-1&&fish.length<8;x+=13){
            if(terrain.surfaces[y*terrain.width+x]!==1)continue;
            const theta=y*Math.PI/(terrain.height-1),phi=x*2*Math.PI/(terrain.width-1);
            const p=[Math.sin(theta)*Math.cos(phi),Math.cos(theta),Math.sin(theta)*Math.sin(phi)];
            const g=anchored(p);if(put(g,'fish')){g.translateY(.1);fish.push(g);}
        }
    }
    // 资源点与建筑只根据 C++ 快照创建表现对象。
    const resourceModels=island.estate.resources.map(node=>{
        const g=anchored(node.p),body=new T.Group();g.add(body);
        if(node.kind===1&&!put(body,treeId(0))){
            part(body,cube,0x9a6948,[0,.55,0],[.28,1.1,.28]);
            oval(body,treeColor,0,1.35,0,.78,.84,.72);
            oval(body,treeAccent,.45,1.42,.18,.5,.55,.5);
        }else if(node.kind!==1&&!put(body,'rock')){
            oval(body,rockColor,0,.36,0,.65,.5,.59);
            oval(body,0xc4d5ca,.28,.45,-.12,.32,.33,.35);
        }
        oval(g,0xc6ad80,0,.03,0,.42,.05,.4);
        return body;
    });
    const buildingModels=new Map();
    function buildingModel(item){
        const g=new T.Group();surface.add(g);orient(g,item.p,item.f,surfaceRadius(item.p)-.025);
        if(item.kind===1){
            if(put(g,'bench'))return g;
            part(g,cube,0xc58f59,[0,.45,0],[1.15,.16,.47]);
            part(g,cube,0xd6a36d,[0,.78,.18],[1.15,.42,.12]);
            for(const x of [-.42,.42])part(g,cube,0x8b7157,[x,.21,0],[.12,.42,.35]);
        }else if(!put(g,style===2?'cabin':'house')){
            part(g,cube,0xffe6b8,[0,.73,0],[1.55,1.45,1.35]);
            const roof=part(g,new T.ConeGeometry(1,1,4),0xce8164,[0,1.73,0],[1.42,.85,1.42]);roof.rotation.y=Math.PI/4;
            part(g,cube,0x719990,[0,.45,-.69],[.45,.9,.08]);
            part(g,cube,0xf4c66b,[.48,.85,-.69],[.28,.28,.08]);
        }
        return g;
    }
    const bushes=[],actors=[island.player,...island.animals].map(a=>{
        const kind=a.kind||'player',g=new T.Group(),model=art?.actor(kind==='player'?'player':kind==='beast'?(style===4?'beast':'armabee'):'rabbit');
        if(model){
            g.add(model.object);g.animation=model;
            if(kind==='player'){
                g.name='player-actor';
                // 斧柄中心即握持原点；同一装备槽只有一个实例，由手骨骼驱动。
                const tool=new T.Group();tool.name='main-hand-tool';
                part(tool,cube,0xa97143,[0,0,0],[.065,.53,.065]);
                g.toolHead=part(tool,cube,0xb1b5ab,[.085,.205,0],[.22,.15,.08]);
                g.toolHead.material=g.toolHead.material.clone();
                g.tool=model.equipMainHand(tool);
            }
        }
        else{const fallback=figure(kind);g.add(fallback);g.tool=fallback.tool;}
        if(kind==='player')g.name='player-actor';
        surface.add(g);return g;
    });
    // 地表材质采用抖动渐隐，保留深度写入；已加载模型不重复创建。
    function fadeDetails(fade){
        surface.visible=fade>.002;
        if(!surface.visible)return;
        if(fade===previousFade)return;
        surface.traverse(obj=>{
            if(!obj.isMesh)return;
            for(const m of Array.isArray(obj.material)?obj.material:[obj.material]){
                if(!detailMaterials.has(m))detailMaterials.set(m,{opacity:m.opacity,alphaHash:m.alphaHash});
            }
        });
        for(const [m,original] of detailMaterials){
            m.opacity=original.opacity*fade;
            const hash=original.alphaHash||fade<.999;
            if(m.alphaHash!==hash){m.alphaHash=hash;m.needsUpdate=true;}
        }
        previousFade=fade;
    }
    let frameState=null;
    function draw(island,dt,time,moving){
        const width=canvas.clientWidth,height=canvas.clientHeight;
        if(canvas.width!==Math.floor(width*renderer.getPixelRatio()) || canvas.height!==Math.floor(height*renderer.getPixelRatio())){
            renderer.setSize(width,height,false);camera.aspect=width/Math.max(1,height);camera.updateProjectionMatrix();orbit.resize(camera.aspect);
        }
        const cameraState=orbit.update(island.player,surfaceRadius(island.player.p),island.height,island.stance,dt);
        const {surface:surfaceFade,space,distance,up,forward:viewForward,playerTarget:target}=cameraState;
        const weather=island.planet.weather;
        const light=(weather?.72:1)*(.20+.80*Math.max(0,Math.sin((island.estate.day_fraction-.25)*2*Math.PI)));
        ambient.intensity=.55+1.75*light;sun.intensity=.25+1.95*light;
        scene.background=sky.copy(skyNight).lerp(skyDay,light);
        if(weather===2)sky.lerp(new T.Color(0xd3bb92),.45);
        if(weather===3)sky.lerp(new T.Color(0xe2eaf1),.35);
        sky.lerp(spaceColor,space);
        universe.update(camera,height,light);
        if(surfaceFade>.002){
        island.estate.resources.forEach((node,i)=>{resourceModels[i].visible=node.ready===0;});
        const live=new Set(island.estate.buildings.map(b=>b.id));
        for(const [id,g] of buildingModels)if(!live.has(id)){surface.remove(g);buildingModels.delete(id);}
        for(const b of island.estate.buildings)if(!buildingModels.has(b.id))buildingModels.set(b.id,buildingModel(b));
        island.bushes.forEach((b,i)=>{
            if(!bushes[i]){
                const g=anchored(b.p);
                if(!put(g,'bush'))oval(g,0x568654,0,.4,0,.69,.52,.62);
                const fruit=new T.Group();g.add(fruit);
                for(let j=0;j<8;j++)oval(fruit,0xe66358,.53*Math.cos(j),.48+.17*(j%2),.49*Math.sin(j),.105,.12,.105);
                bushes.push(fruit);
            }
            bushes[i].visible=b.ready===0;
        });
        [island.player,...island.animals].forEach((a,i)=>{
            const g=actors[i];orient(g,a.p,a.f,surfaceRadius(a.p));
            if(i===0){
                const sprinting=island.stance==='sprint', guarding=island.stance==='guard';
                const bob=moving && !island.height?Math.abs(Math.sin(time*(sprinting?14:8)))*.09:0;
                g.translateY(island.height+bob);
                g.scale.y=island.stance==='crouch'?.62:guarding?.88:1;
                if(sprinting)g.rotateX(-.15);
                g.animation?.play(island.swing>0?['1h_melee_attack_chop','chop','attack','swing']:island.height?['jump']:guarding?['block_idle','blocking','block','guard','idle']:moving?(sprinting?['run','walk']:['walk','run']):['idle'],dt);
                if(g.toolHead)g.toolHead.material.color.setHex(island.shop.tool_equipped?0xbccce1:0xa1aaa0);
                // 真实骨骼模型由动画带动斧子；仅几何占位使用简化的挥动。
                if(!g.animation&&g.tool){
                    const cycle=island.swing_duration;
                    g.tool.rotation.x=-.3-1.6*Math.sin(island.swing/cycle*Math.PI);
                    g.tool.rotation.z=guarding?1.15:0;
                }
            }else{
                g.animation?.play(a.mode==='charge'?['run','attack']:a.mode==='rest'?['idle']:['walk','idle'],dt);
                g.scale.y=a.mode==='windup'?.68:a.mode==='rest'?.48:1;
                g.rotateZ(a.mode==='stunned'?Math.sin(time*12)*.18:0);
            }
        });
        sight.origin.copy(target);
        sight.direction.subVectors(camera.position,target).normalize();
        for(const {group,bounds} of scenery){
            group.visible=distance>35||!(sight.intersectBox(bounds,intersection) && intersection.distanceTo(target)<camera.position.distanceTo(target));
        }
        }
        // 即便不更新远处地表细节，业务仍在 C++ 中独立运行。
        fadeDetails(surfaceFade);
        const right=viewForward.clone().cross(up);
        sun.position.copy(up).multiplyScalar(35).addScaledVector(viewForward,-20).addScaledVector(right,-15);
        renderWeather(island,dt,surfaceRadius(island.player.p),(1-space)*surfaceFade);
        frameState={distance,surface:surfaceFade,space,...universe.stats()};
        renderer.render(scene,camera);
        return frameState;
    }
    draw.pickPlanet=(x,y)=>frameState?universe.pick(x,y,canvas,camera,terrainModel.mesh):null;
    draw.isSurfaceView=()=>!frameState||frameState.space<.5;
    draw.rotate=orbit.rotate;draw.home=orbit.home;draw.overview=orbit.overview;
    return draw;
}
