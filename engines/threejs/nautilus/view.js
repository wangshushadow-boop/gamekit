import * as T from '../vendor/three.module.js';
import {terrainView} from './planet-view.js';
import {createWeatherView} from './weather-view.js';
import {createOrbitCamera} from './camera.js';
import {createUniverseView} from './universe-view.js';
import {attachTool} from './character-visual.js';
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
const pyramid=new T.ConeGeometry(1,1,4);
const cylinder=new T.CylinderGeometry(1,1,1,12);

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

export function createView(canvas,island,terrain,art,planets,rules,scenery) {
    let presentation=rules.presentation;
    const config=structuredClone(rules.camera);
    const renderer=new T.WebGLRenderer({canvas,antialias:true,alpha:true});
    renderer.setPixelRatio(Math.min(devicePixelRatio,2));
    const scene=new T.Scene(),camera=new T.PerspectiveCamera(49,1,.08,220);
    camera.name='nautilus-world-camera'; // 独立于角色预览等离屏相机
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
    const homeCos=Math.cos(6/R),homeSin=Math.sin(6/R);
    function surfaceRadius(p){
        const up=p[1]*homeCos-p[2]*homeSin;
        if(up>0){
            const x=Math.abs(p[0]*R/up),z=(p[2]*homeCos+p[1]*homeSin)*R/up;
            if(x<=3&&Math.abs(z)<=2.5)return (R+.5)/up;
            if(x<=.84&&z>2.5&&z<4.5)return (R+.1*Math.ceil((4.5-z)/.4))/up;
        }
        return R+terrainModel.sample(p).height;
    }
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
    // 出生住宅与 collision.cpp 共用米制布局，门洞朝出生点。
    const home=anchored(decorativePoint(0,-6,R)),roof=new T.Group(),walls=[];
    home.position.setLength(R);
    home.add(roof);
    const timber=0x654435;
    function wall(pos,size){
        const group=new T.Group();home.add(group);
        part(group,cube,0xf4d8a1,pos,size);
        walls.push([group,new T.Box3().setFromCenterAndSize(vec(pos),vec(size)).expandByScalar(.28)]);
        return group;
    }
    wall([0,1.45,-2.5],[6,3.5,.3]);
    part(home,cube,0xb17c49,[0,.1,0],[6,.8,5]);
    for(let i=0;i<5;i++){
        const top=.5-.1*i;
        part(home,cube,0xbfa887,[0,(top-.35)*.5,2.7+.4*i],[1.68,top+.35,.4]);
    }
    for(const side of [-1,1]){
        wall([3*side,1.45,0],[.3,3.5,5]);
        const front=wall([2*side,1.45,2.5],[2,3.5,.3]);
        part(front,cube,timber,[side,1.45,2.5],[.3,3.5,.36]);
        part(front,cube,timber,[2*side,1.6,2.67],[1.2,1.3,.1]);
        for(const dx of [-.26,.26])part(front,cube,0x7eb4bd,[2*side+dx,1.6,2.74],[.46,1.1,.06]);
        part(roof,cube,0xad4932,[1.7*side,3.85,0],[3.9,.22,6]).rotation.z=-side*Math.atan(.5);
        for(const h of [.29,.68]){
            part(home,cube,0xb17c49,[3*side,h,4.25],[.11,.13,3.5]);
            part(home,cube,0xb17c49,[2*side,h,6],[2,.13,.11]);
        }
        for(let i=0;i<=4;i++)part(home,cube,timber,[3*side,.35,2.5+i*.875],[.18,1.2,.18]);
        for(const x of [1,2])part(home,cube,timber,[x*side,.35,6],[.18,1.2,.18]);
    }
    for(let i=0;i<10;i++)part(roof,cube,0xb17c49,[0,3.2+i*.15,0],[6.1-i*.6,.16,5.25]);
    part(roof,cube,timber,[0,2.93,2.5],[2.25,.54,.38]);
    const roofBounds=new T.Box3(vec([-3.5,2.65,-3]),vec([3.5,5.25,3]));
    function cutaway(player){
        const p=home.worldToLocal(player),eye=home.worldToLocal(camera.position.clone());
        const inside=Math.abs(p.x)<3.1&&Math.abs(p.z)<2.7&&p.y<3.2;
        p.y+=1;
        const ray=new T.Ray(p,eye.clone().sub(p).normalize()),hit=new T.Vector3();
        const blocks=box=>box.containsPoint(p)||(ray.intersectBox(box,hit)&&hit.distanceToSquared(p)<=eye.distanceToSquared(p));
        roof.visible=!inside&&!blocks(roofBounds);
        for(const [group,box] of walls)group.visible=!blocks(box);
    }
    function house(p){
        const g=anchored(p);
        g.rotateY(Math.PI);
        g.userData.obstacleKind=1;
        if(put(g,'house'))return;
        oval(g,0xc9b88b,0,.03,0,2.1,.15,1.85);
        part(g,cube,0xffe1ad,[0,1.05,0],[2.35,2,1.85]);
        const roof=part(g,pyramid,0xc26349,[0,2.65,0],[2.15,1.65,2]);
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
    // 位置与类型来自 C++ 静态实体目录；花草和地砖仍是无碰撞装饰。
    const roles={2:'rock',3:'tree',4:'tree_alt',5:'pine',6:'dry_tree',7:'table',8:'chair',9:'ship'};
    for(const node of scenery){
        if(node.kind===10||node.kind===11)continue;
        if(node.kind===1){house(node.p);continue;}
        const g=anchored(node.p);g.userData.obstacleKind=node.kind;
        if(put(g,roles[node.kind]))continue;
        if(node.kind===2)oval(g,rockColor,0,.5,0,node.radius_m,.55,node.radius_m*.9);
        else if(node.kind>=3&&node.kind<=6){
            part(g,cube,0x96684b,[0,1,0],[node.radius_m*1.4,2,node.radius_m*1.4]);
            oval(g,treeColor,0,2.1,0,1.12,.95,1.12);
            oval(g,treeAccent,.55,1.85,.15,.75,.77,.7);
        }else{
            part(g,cube,0xc9b88b,[0,.45,0],[node.radius_m*1.4,.85,node.radius_m*1.4]);
        }
    }
    for(let i=0;i<6;i++){
        const tile=anchored(decorativePoint(-2.8+i*.48,-.7+i*.17,R));
        oval(tile,0xd9c7a0,0,.035,0,.34,.07,.25);
    }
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
        const g=anchored(node.p),body=new T.Group();g.add(body);g.userData.resourceKind=node.kind;
        if(node.kind===1&&!put(body,treeId(0))){
            part(body,cube,0x9a6948,[0,.55,0],[.28,1.1,.28]);
            oval(body,treeColor,0,1.35,0,.78,.84,.72);
            oval(body,treeAccent,.45,1.42,.18,.5,.55,.5);
        }else if(node.kind!==1&&!put(body,'rock')){
            oval(body,rockColor,0,.36,0,.65,.5,.59);
            oval(body,0xc4d5ca,.28,.45,-.12,.32,.33,.35);
        }
        const marker=oval(g,0xc6ad80,0,.03,0,.42,.05,.4);
        marker.material=marker.material.clone();
        return {body,marker};
    });
    const buildingModels=new Map();
    function buildingModel(item){
        const g=new T.Group();surface.add(g);g.userData.buildingId=item.id;orient(g,item.p,item.f,surfaceRadius(item.p)-.025);
        const visual=presentation.buildings[item.kind];
        if(visual==='bench'){
            if(put(g,'bench'))return g;
            part(g,cube,0xc58f59,[0,.45,0],[1.15,.16,.47]);
            part(g,cube,0xd6a36d,[0,.78,.18],[1.15,.42,.12]);
            for(const x of [-.42,.42])part(g,cube,0x8b7157,[x,.21,0],[.12,.42,.35]);
        }else if(visual==='warehouse'){
            // 箍带和前侧搭扣让仓储箱的朝向在预览中也清晰可见。
            part(g,cube,0xac7748,[0,.43,0],[1.5,.72,.92]);
            part(g,cube,0xcb9455,[0,.85,0],[1.57,.17,.98]);
            for(const x of [-.52,.52])part(g,cube,0x5b625a,[x,.48,0],[.12,.91,1.0]);
            part(g,cube,0xd5b261,[0,.69,-.50],[.20,.23,.07]);
        }else if(visual==='farmland'){
            part(g,cube,0x654534,[0,.07,0],[1.65,.20,1.22]);
            for(const x of [-.79,.79])part(g,cube,0xb38a59,[x,.17,0],[.09,.19,1.30]);
            for(const z of [-.60,.60])part(g,cube,0xb38a59,[0,.17,z],[1.66,.19,.09]);
            for(const x of [-.48,0,.48])part(g,cube,0x815536,[x,.17,0],[.19,.13,1.04]);
        }else if(visual==='furnace'){
            part(g,cylinder,0x746252,[0,.17,0],[.59,.32,.59]);
            oval(g,0x557e76,0,.65,0,.59,.53,.59);
            part(g,cylinder,0xb28c52,[0,.95,0],[.49,.14,.49]);
            part(g,cone,0x46756b,[0,1.14,0],[.54,.31,.54]);
            oval(g,0xd9ad67,0,1.33,0,.09,.11,.09);
            part(g,cube,0x463c35,[0,.19,-.55],[.31,.20,.08]);
        }else if(visual==='cabin'&&!put(g,style===2?'cabin':'house')){
            part(g,cube,0xffe6b8,[0,.73,0],[1.55,1.45,1.35]);
            const roof=part(g,pyramid,0xce8164,[0,1.73,0],[1.42,.85,1.42]);roof.rotation.y=Math.PI/4;
            part(g,cube,0x719990,[0,.45,-.69],[.45,.9,.08]);
            part(g,cube,0xf4c66b,[.48,.85,-.69],[.28,.28,.08]);
        }
        return g;
    }
    const bushes=[],actors=new Map();
    function actorModel(a,i){
        const kind=a.kind||'player',g=new T.Group(),model=art?.actor(kind==='player'?'player':kind==='beast'?(style===4?'beast':'armabee'):'rabbit');
        if(model){
            g.add(model.object);g.animation=model;
            if(kind==='rabbit'){
                model.sample('idle',0);
                g.updateMatrixWorld(true);
                const feet=[];
                model.object.traverse(node=>{
                    if(node.isBone&&/^foot[lr]$/i.test(node.name.replace(/[._]/g,'')))
                        feet.push(node.getWorldPosition(new T.Vector3()));
                });
                if(feet.length===2)model.object.position.sub(feet[0].lerp(feet[1],.5)).y+=.025;
            }
            if(kind==='player'){
                g.name=i===0?'player-actor':'npc-combatant';
                g.gear=attachTool(model,presentation.equipment);g.tool=g.gear.tool;
            }
        }
        else{const fallback=figure(kind);g.add(fallback);g.tool=fallback.tool;}
        if(kind==='player')g.name=i===0?'player-actor':'npc-combatant';
        surface.add(g);return g;
    }
    function removeActor(id,g){
        surface.remove(g);actors.delete(id);
        // 只释放本角色的装备材质。原始模型的几何体和材质由多个实例共享。
        g.gear?.dispose(material=>detailMaterials.delete(material));
    }
    const arrowModels=new Map(),arrowGeometry=new T.BoxGeometry(.035,.68,.035),arrowMaterial=new T.MeshStandardMaterial({color:0xe9c785});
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
    let motionTick=null,lastPlayerPosition=null,playerMoving=false,playerBackward=false;
    function draw(island,dt,time,moving){
        if(motionTick!==island.tick){
            const p=island.player.p,forward=island.player.f;
            const delta=lastPlayerPosition?p.map((v,i)=>v-lastPlayerPosition[i]):[0,0,0];
            playerMoving=delta.some(v=>Math.abs(v)>1e-6);
            playerBackward=delta.reduce((sum,v,i)=>sum+v*forward[i],0)<0;
            lastPlayerPosition=p.slice();motionTick=island.tick;
        }
        const width=canvas.clientWidth,height=canvas.clientHeight;
        if(canvas.width!==Math.floor(width*renderer.getPixelRatio()) || canvas.height!==Math.floor(height*renderer.getPixelRatio())){
            renderer.setSize(width,height,false);camera.aspect=width/Math.max(1,height);camera.updateProjectionMatrix();orbit.resize(camera.aspect);
        }
        const cameraState=orbit.update(island.player,surfaceRadius(island.player.p),island.height,island.stance,dt);
        const {surface:surfaceFade,space,distance,up,forward:viewForward}=cameraState;
        const weather=island.planet.weather;
        const light=(weather?.72:1)*(.20+.80*Math.max(0,Math.sin((island.estate.day_fraction-.25)*2*Math.PI)));
        ambient.intensity=.55+1.75*light;sun.intensity=.25+1.95*light;
        scene.background=sky.copy(skyNight).lerp(skyDay,light);
        if(weather===2)sky.lerp(new T.Color(0xd3bb92),.45);
        if(weather===3)sky.lerp(new T.Color(0xe2eaf1),.35);
        sky.lerp(spaceColor,space);
        universe.update(camera,height,light);
        if(surfaceFade>.002){
        island.estate.resources.forEach((node,i)=>{
            // 采集冷却改变地面标记，不删除有碰撞的树木/石头。
            resourceModels[i].marker.material.color.setHex(node.ready===0?0xc6ad80:0x84745e);
        });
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
        const roster=[island.player,...island.animals];
        const visibleIds=new Set(roster.map(a=>a.id));
        for(const [id,g] of actors)if(!visibleIds.has(id))removeActor(id,g);
        roster.forEach((a,i)=>{
            if(!actors.has(a.id))actors.set(a.id,actorModel(a,i));
            const g=actors.get(a.id);orient(g,a.p,a.f,surfaceRadius(a.p));
            const combat=island.combat_actors.get(a.id);
            if(combat&&a.mode!=='rest'){
                const sprinting=combat.stance===1,guarding=combat.stance===3,crouching=combat.stance===2,dodging=combat.stance===4||combat.stance===5;
                const moving=i===0?playerMoving:combat.moving;
                const bob=!g.animation&&moving&&!combat.height?Math.abs(Math.sin(time*(sprinting?14:8)))*.09:0;
                g.position.set(...combat.world_origin);g.translateY(bob);g.scale.y=!g.animation&&crouching?.62:1;
                let names=['idle_loop'],phase=null;
                if(dodging){
                    if(combat.stance===4)names=['roll'];
                    else{
                        const f=new T.Vector3(...a.f),d=new T.Vector3(...combat.evade),up=new T.Vector3(...a.p),right=new T.Vector3().crossVectors(f,up);
                        const x=d.dot(right),z=d.dot(f);
                        names=[Math.abs(x)>Math.abs(z)?(x>0?'dodge_right':'dodge_left'):(z<0?'dodge_backward':'dodge_forward')];
                    }
                    phase=combat.dodge_phase;
                }else if(combat.stage===5||combat.stage===6){
                    names=[combat.animation];phase=combat.pose_phase;
                }else if(combat.stage>=2&&combat.stage<=4){
                    names=[combat.animation];phase=combat.pose_phase;
                }else if(combat.switch_phase>=0){
                    names=[combat.switch_animation];phase=combat.switch_phase;
                }else if(combat.height)names=['jump_loop'];
                else if(guarding){names=[combat.guard_animation];phase=combat.guard_phase;}
                else if(combat.flags&16)names=[combat.aim_animation];
                else if(crouching)names=[moving?'crouch_fwd_loop':'crouch_idle_loop'];
                else if(moving)names=[sprinting?'sprint_loop':'walk_loop'];
                const backwards=i===0&&playerBackward&&['walk_loop','crouch_fwd_loop'].includes(names[0]);
                if(g.animation&&!g.animation.play(names,dt,phase,backwards)&&phase!==null&&((combat.stage>=2&&combat.stage<=6)||combat.switch_phase>=0||guarding))throw Error('角色战斗动画缺失 '+names[0]);
                if(g.gear)g.gear.update(combat.equipment_visuals);
                else if(g.tool)g.tool.visible=!!combat.held_info;
                if(!g.animation&&g.tool){
                    g.tool.rotation.x=-.3-1.6*Math.sin(combat.duration>0?combat.elapsed/combat.duration*Math.PI:0);
                    g.tool.rotation.z=guarding?1.15:0;
                }
            }else{
                g.walkLeft=g.lastPosition&&g.position.distanceToSquared(g.lastPosition)>1e-8 ? .18 : Math.max(0,(g.walkLeft||0)-dt);
                g.lastPosition??=new T.Vector3();g.lastPosition.copy(g.position);
                g.animation?.play(a.mode==='charge' ?['run','attack']:a.mode==='chase'?['run','walk']:a.mode==='rest'||!g.walkLeft?['idle']:['walk','idle'],dt);
                g.scale.y=a.mode==='windup'?.68:a.mode==='rest'?.48:1;
                g.rotateZ(a.mode==='stunned'?Math.sin(time*12)*.18:0);
            }
        });
        const liveArrows=new Set(island.arrows.map(a=>a.id));
        for(const [id,node] of arrowModels)if(!liveArrows.has(id)){surface.remove(node);arrowModels.delete(id);}
        for(const arrow of island.arrows){
            if(!arrowModels.has(arrow.id)){const node=new T.Mesh(arrowGeometry,arrowMaterial);surface.add(node);arrowModels.set(arrow.id,node);}
            const node=arrowModels.get(arrow.id),direction=new T.Vector3(...arrow.direction).normalize();
            node.position.set(...arrow.p).addScaledVector(direction,-.34);node.quaternion.setFromUnitVectors(new T.Vector3(0,1,0),direction);
        }
        // 不再因人物与相机之间存在障碍而隐藏实体。远景仍由统一 LOD 控制。
        }
        // 即便不更新远处地表细节，业务仍在 C++ 中独立运行。
        fadeDetails(surfaceFade);
        const right=viewForward.clone().cross(up);
        sun.position.copy(up).multiplyScalar(35).addScaledVector(viewForward,-20).addScaledVector(right,-15);
        renderWeather(island,dt,surfaceRadius(island.player.p),(1-space)*surfaceFade);
        frameState={heading:viewForward,distance,surface:surfaceFade,space,...universe.stats()};
        cutaway(vec(island.player.p).multiplyScalar(surfaceRadius(island.player.p)+island.height));
        renderer.render(scene,camera);
        return frameState;
    }
    let ghost=null;
    const ghostMaterial=new T.MeshBasicMaterial({color:0x5bddab,transparent:true,opacity:.53,depthWrite:false});
    draw.setPlacementPreview=preview=>{
        if(!preview||preview.kind!==ghost?.userData.previewKind){
            if(ghost){surface.remove(ghost);ghost=null;}
            if(!preview)return;
            ghost=buildingModel(preview);ghost.userData.previewKind=preview.kind;
            ghost.traverse(obj=>{if(obj.isMesh)obj.material=ghostMaterial;});
        }
        orient(ghost,preview.p,preview.f,surfaceRadius(preview.p)-.025);
        ghostMaterial.color.setHex(preview.allowed?0x5bddab:0xe8816e);
    };
    draw.applyCamera=next=>{
        for(const section of ['camera','universe','lod'])Object.assign(config[section],next[section]);
        orbit.resize(camera.aspect,universe.rescale());
    };
    draw.applyPresentation=next=>{
        // 用最新定义从初始姿态挂载装备，避免把当前动画姿势当作骨骼原点。
        if(JSON.stringify(presentation.equipment)!==JSON.stringify(next.equipment)||
            presentation.assets.bindings.player?.height_m!==next.assets.bindings.player?.height_m||
            presentation.assets.bindings.player?.rotation_rad!==next.assets.bindings.player?.rotation_rad){
            for(const [id,g] of actors)if(g.gear)removeActor(id,g);
        }
        if(JSON.stringify(presentation.buildings)!==JSON.stringify(next.buildings)){
            for(const model of buildingModels.values())surface.remove(model);
            buildingModels.clear();
            draw.setPlacementPreview(null);
        }
        presentation=next;
        previousFade=-1;
    };
    draw.pickPlanet=(x,y)=>frameState?universe.pick(x,y,canvas,camera,terrainModel.mesh):null;
    draw.isSurfaceView=()=>!frameState||frameState.space<.5;
    draw.rotate=orbit.rotate;draw.home=orbit.home;draw.overview=orbit.overview;
    draw.dispose=()=>{
        orbit.dispose();
        const geometries=new Set(),materials=new Set();
        scene.traverse(node=>{
            if(node.geometry)geometries.add(node.geometry);
            for(const material of [].concat(node.material||[]))materials.add(material);
        });
        for(const geometry of geometries)geometry.dispose();
        for(const material of materials)material.dispose();
        renderer.dispose();

    };
    return draw;
}
