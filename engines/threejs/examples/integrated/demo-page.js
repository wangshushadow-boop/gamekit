import * as THREE from './vendor/three.module.js';

// 示例场景持有位姿，角色数值和装备状态从 C API 快照读取。
const $=id=>document.getElementById(id);
const labels={iron_sword:'铁剑',steel_sword:'钢剑',iron_helmet:'铁盔',bread:'面包'};
const slotNames=['主手','副手','头部','胸部','腿部','脚部','戒指'];
const equipmentErrors={2:'角色无效或已死亡',6:'没有对应装备规则',8:'物品不在背包中',9:'装备槽不兼容',10:'槽位已占用，请使用换装',11:'槽位为空',12:'背包槽位不足',13:'超过重量上限',14:'属性修正失败'};
const inventoryErrors={1:'参数无效',2:'未知物品',5:'物品不存在',6:'数量不足',7:'槽位不足',8:'超过重量上限',9:'物品类型不同'};
let client,state,combat,rule,enemy,selected=0n;
const enemyId=2n;
const playerPose={x:0,y:0,z:0,yaw_rad:0};
const enemyPose={x:0,y:0,z:3,yaw_rad:Math.PI};
const definitions=new Map();
function status(text,error=false){$('status').textContent=text;$('status').classList.toggle('error',error);}
function quantity(){const n=Number($('quantity').value);if(!Number.isInteger(n)||n<1||n>1000)throw new Error('请输入 1–1000 的整数');return n;}
function execute(fn,kind='equipment'){
    try{
        const code=fn();refresh();
        const errors=kind==='inventory'?inventoryErrors:kind==='equipment'?equipmentErrors:{6:'角色已经死亡，操作被拒绝'};
        status(code===0?'操作成功':(errors[code]||'操作失败，错误码 '+code),code!==0);
    }catch(e){status(e.message,true);}
}

// 最小低多边形角色；无需外部模型文件。装备显隐由真实槽位 ID 驱动。
const scene=new THREE.Scene();scene.background=new THREE.Color(0x15232f);
const renderer=new THREE.WebGLRenderer({antialias:true});renderer.setPixelRatio(Math.min(devicePixelRatio,2));
renderer.domElement.setAttribute('aria-label','三维步兵');$('scene').appendChild(renderer.domElement);
const camera=new THREE.PerspectiveCamera(43,1,0.1,100);
scene.add(new THREE.HemisphereLight(0xe6f0ff,0x485467,2.2));
const light=new THREE.DirectionalLight(0xffefd8,3);light.position.set(4,8,6);scene.add(light);
const ground=new THREE.GridHelper(24,24,0x526579,0x354553);ground.position.y=-0.015;scene.add(ground);
const floor=new THREE.Mesh(new THREE.PlaneGeometry(24,24),new THREE.MeshStandardMaterial({color:0x243441,roughness:1}));floor.rotation.x=-Math.PI/2;floor.position.y=-0.04;scene.add(floor);
const player=new THREE.Group();scene.add(player);
const body=new THREE.Group();player.add(body);
const fabric=new THREE.MeshStandardMaterial({color:0x447baf,roughness:.8});
const leather=new THREE.MeshStandardMaterial({color:0x544436,roughness:.9});
const skin=new THREE.MeshStandardMaterial({color:0xd8b58c,roughness:1});
const metal=new THREE.MeshStandardMaterial({color:0xa3adb8,metalness:.6,roughness:.4});
const steel=new THREE.MeshStandardMaterial({color:0xd6ebf4,metalness:.8,roughness:.25});
function cube(w,h,d,x,y,z,material,parent=body){
    const mesh=new THREE.Mesh(new THREE.BoxGeometry(w,h,d),material);mesh.position.set(x,y,z);parent.add(mesh);return mesh;
}
cube(.52,.64,.32,0,1.12,0,fabric);
cube(.32,.34,.30,0,1.64,0,skin);
for(const side of [-1,1]){
    cube(.20,.64,.24,side*.15,.36,0,leather);
    cube(.23,.17,.33,side*.15,.10,.045,leather);
    cube(.18,.56,.20,side*.37,1.10,0,fabric);
    cube(.17,.17,.18,side*.37,.78,0,skin);
}
cube(.55,.10,.34,0,.86,0,leather);
const helmet=cube(.42,.27,.40,0,1.76,0,metal);
const sword=new THREE.Group();sword.position.set(-.38,.78,.12);sword.rotation.x=Math.PI/5;body.add(sword);
const blade=cube(.085,.76,.045,0,.40,0,metal,sword);
cube(.26,.06,.09,0,.02,0,metal,sword);cube(.07,.19,.07,0,-.10,0,leather,sword);
helmet.visible=sword.visible=false;
const enemyModel=body.clone(true);const enemyFabric=new THREE.MeshStandardMaterial({color:0xa85a48,roughness:.8});
enemyModel.traverse(o=>{if(o.isMesh&&o.material===fabric)o.material=enemyFabric;});scene.add(enemyModel);
function resize(){const w=$('scene').clientWidth,h=$('scene').clientHeight;if(w&&h){renderer.setSize(w,h,false);camera.aspect=w/h;camera.updateProjectionMatrix();if(state)render3d();}}
new ResizeObserver(resize).observe($('scene'));resize();
function render3d(){
    const c=state.character;
    player.position.set(c.x,c.y,c.z);player.rotation.y=c.yaw_rad;
    body.rotation.z=c.alive?0:Math.PI/2;
    body.position.y=c.alive?0:.24;
    sword.visible=state.slots[0]!==0n;helmet.visible=state.slots[2]!==0n;
    blade.material=definitions.get(state.slots[0])==='steel_sword'?steel:metal;
    enemyModel.position.set(enemy.x,enemy.y+(enemy.alive?0:.24),enemy.z);
    enemyModel.rotation.set(0,enemy.yaw_rad,enemy.alive?0:Math.PI/2);
    // 从角色位置跟随，视角保持固定。
    camera.position.set(c.x+3.2,c.y+2.7,c.z+5.0);camera.lookAt(c.x,c.y+.9,c.z);
    renderer.render(scene,camera);
    $('position').textContent='位置 X '+c.x.toFixed(2)+' / Z '+c.z.toFixed(2);
    $('scene').dataset.mainHand=String(state.slots[0]);$('scene').dataset.head=String(state.slots[2]);
    $('scene').dataset.swordVisible=String(sword.visible);$('scene').dataset.helmetVisible=String(helmet.visible);
    $('scene').dataset.alive=String(c.alive);
}
function meter(id,value,max){$(id).textContent=value+' / '+max;$(id+'-bar').style.width=(max?Math.max(0,Math.min(100,value/max*100)):0)+'%';}
function refresh(){
    state=client.snapshot();
    const c=Object.assign(state.character,playerPose);
    enemy={...client.characterSnapshot(enemyId),...enemyPose};
    $('enemy-health').textContent=enemy.health+' / '+enemy.max_health;
    $('enemy-status').textContent=enemy.alive?'存活':'死亡';
    $('enemy-distance').textContent=Math.hypot(c.x-enemy.x,c.z-enemy.z).toFixed(2)+' m';
    $('attack-enemy').disabled=!c.alive||!enemy.alive;
    $('enemy-attack').disabled=!c.alive||!enemy.alive;
    $('attack').textContent=c.attack;$('defense').textContent=c.defense;
    $('base-attack').textContent='基础 '+c.base_attack;$('base-defense').textContent='基础 '+c.base_defense;
    meter('health',c.health,c.max_health);meter('stamina',c.stamina,c.max_stamina);
    $('character-info').textContent='ID '+c.id+' · '+(c.alive?'存活':'死亡')+' · 移速 '+c.movement_speed_mps+' m/s';
    $('bag-info').textContent=state.bag.used_slots+'/'+state.bag.max_slots+' 槽 · '+state.bag.weight_g+'/'+state.bag.max_weight_g+' g';
    for(const item of state.bag.items)definitions.set(item.id,item.definition_id);
    if(!state.bag.items.some(i=>i.id===selected))selected=state.bag.items[0]?.id||0n;
    $('slots').replaceChildren();
    state.slots.forEach((id,index)=>{
        const el=document.createElement('div');el.className='slot';el.dataset.slot=index;
        const name=document.createElement('span'),value=document.createElement('strong');
        name.textContent=slotNames[index];value.textContent=id?(labels[definitions.get(id)]||'装备')+' #'+id:'空';el.append(name,value);$('slots').append(el);
    });
    $('items').replaceChildren();
    for(let k=0;k<state.bag.max_slots;k++){
        const item=state.bag.items[k],el=document.createElement(item?'button':'div');
        el.className=item?'item'+(selected===item.id?' active':''):'empty';
        if(item){
            el.dataset.definition=item.definition_id;el.dataset.itemId=String(item.id);
            el.textContent=(labels[item.definition_id]||item.definition_id)+' × '+item.quantity+' / '+item.max_stack+' · #'+item.id;
            el.onclick=()=>{selected=item.id;const def=definitions.get(selected);if(def==='iron_helmet')$('slot').value='2';else if(def==='iron_sword'||def==='steel_sword')$('slot').value='0';refresh();};
        }else el.textContent='空槽';
        $('items').append(el);
    }
    $('target').replaceChildren();
    for(const item of state.bag.items){
        if(item.id===selected)continue;
        const opt=document.createElement('option');opt.value=String(item.id);opt.textContent=(labels[item.definition_id]||item.definition_id)+' #'+item.id;$('target').append(opt);
    }
    $('equip').disabled=$('swap').disabled=$('remove').disabled=$('split').disabled=!selected;
    $('merge').disabled=!selected||!$('target').options.length;
    render3d();
}
function move(dx,dz){
    const c=state.character,step=c.movement_speed_mps*.2;
    if(!c.alive)return status('角色已经死亡，操作被拒绝',true);
    playerPose.x=Math.max(-10,Math.min(10,c.x+dx*step));
    playerPose.z=Math.max(-10,Math.min(10,c.z+dz*step));
    playerPose.yaw_rad=Math.atan2(dx,dz);
    refresh();status('操作成功');
}
// 业务层决定攻击者、目标、时机和生命值写入；Combat 仅返回数值结果。
function attackTarget(source,target){
    try{
        if(!source.alive||!target.alive){status('攻击者或目标已死亡',true);return;}
        const dx=target.x-source.x,dz=target.z-source.z,distance=Math.hypot(dx,dz);
        const dot=distance?(Math.sin(source.yaw_rad)*dx+Math.cos(source.yaw_rad)*dz)/distance:1;
        const angle=Math.acos(Math.max(-1,Math.min(1,dot)))*180/Math.PI;
        const result=combat.resolve(rule,{hit:{mode:0,distance_m:distance,angle_deg:angle,hit_roll:.5},
            damage:{attack:source.attack,critical_roll:.5},
            defense:{defense:target.defense,resistance:0,block_rate:0,block_damage_multiplier:.5,block_roll:.5}});
        if(!result.hit){$('last-damage').textContent='0';status('未命中：距离或朝向不符合规则');return;}
        const code=client.applyHealth(target.id,-result.final_damage);
        if(code)throw new Error('Character 结算失败 '+code);
        refresh();
        const updated=target.id===enemyId?enemy:state.character;
        const damage=target.health-updated.health;
        $('last-damage').textContent=String(damage);
        status('命中 · 实际伤害 '+damage+(!updated.alive?' · 目标死亡':''));
    }catch(e){status(e.message,true);}
}
(async()=>{
    client=new globalThis.EquipmentClient(await globalThis.createEquipmentModule());client.init();
    combat=new globalThis.CombatClient(await globalThis.createCombatModule());
    rule=combat.load('/combat/example.yaml','melee_basic');
    client.createCharacter(enemyId,'infantry_basic');
    $('attack-range').textContent=rule.range_m.toFixed(1)+' m / ±'+rule.half_angle_deg+'°';
    for(const id of ['iron_sword','steel_sword','iron_helmet'])if(client.add(id)!==0)throw new Error('初始物品创建失败');
    refresh();
    for(const id of ['movement','character-actions','equip-actions','bag-actions','combat-actions'])$(id).disabled=false;
    $('attack-enemy').onclick=()=>attackTarget(state.character,enemy);
    $('enemy-attack').onclick=()=>attackTarget(enemy,state.character);
    $('add').onclick=()=>execute(()=>client.add($('definition').value,quantity()),'inventory');
    $('remove').onclick=()=>execute(()=>client.remove(selected,quantity()),'inventory');
    $('split').onclick=()=>execute(()=>client.split(selected,quantity()),'inventory');
    $('merge').onclick=()=>execute(()=>client.merge(selected,BigInt($('target').value)),'inventory');
    $('equip').onclick=()=>execute(()=>client.equip(Number($('slot').value),selected));
    $('swap').onclick=()=>execute(()=>client.swap(Number($('slot').value),selected));
    $('unequip').onclick=()=>execute(()=>client.unequip(Number($('slot').value)));
    $('damage').onclick=()=>execute(()=>client.health(-25),'character');
    $('heal').onclick=()=>execute(()=>client.health(25),'character');
    $('tire').onclick=()=>execute(()=>client.stamina(-20),'character');
    $('recover').onclick=()=>execute(()=>client.stamina(20),'character');
    const dirs={forward:[0,1],left:[-1,0],back:[0,-1],right:[1,0]};
    for(const [id,d] of Object.entries(dirs))$(id).onclick=()=>move(...d);
    const keys={w:'forward',a:'left',s:'back',d:'right',arrowup:'forward',arrowleft:'left',arrowdown:'back',arrowright:'right'};
    window.addEventListener('keydown',e=>{
        if(e.ctrlKey||e.metaKey||e.altKey||['INPUT','SELECT','TEXTAREA'].includes(e.target?.tagName))return;
        const key=keys[e.key.toLowerCase()];if(key){e.preventDefault();move(...dirs[key]);}
    });
    $('reset').onclick=()=>location.reload();
    status('四模块已就绪；靠近红色目标后攻击，换装后对比伤害。');
})().catch(e=>status(e.message,true));
