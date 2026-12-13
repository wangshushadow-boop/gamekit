import {SessionRequests} from './session-requests.js';
import {createCartesianView} from './cartesian-view.js';
import {connectWorld} from './rtc-session.js';
import {Vector3} from '../vendor/three.module.js';
import {createView} from './view.js';
import {loadArt} from './art.js';
import {readLiveRules} from './live-rules.mjs';
import {mouseKeys} from '../common/input/bindings.mjs';
import {bindSettings} from '../common/input/settings.mjs';
import {createControls} from './input.mjs';

const $=id=>document.getElementById(id);
const login=$('login'),controls=$('controls'),status=$('status'),canvas=$('world-canvas');
const secure=location.protocol==='https:';
$('address').value=secure?'wss://'+location.host+'/nautilus-ws':'ws://'+location.hostname+':28777';
const visualAssets=Promise.all([loadArt().catch(()=>null),fetch(new URL("./config/webrtc.json",import.meta.url)).then(r=>r.json())]);
let bindings,input,settings,rules=null,rulesWarning='';
let socket=null,state=null,draw=null,map=null,sequence=0,timer=0,lastFrame=0,raf=0;
let heading=null,items=[],facilities=[],requests=null;
const poses=new Map(),remoteBuffers=new Map();
const actorCache=new Map(),combatCache=new Map(),reliableTicks=new Map();
function send(kind,args='',continuous=false){
    if(!state||!socket)return;
    if(state.space&&!['V','X','I'].includes(kind))return;
    const error=requests.send(state,kind,String(args),continuous);
    if(error)status.textContent=error;
}
function held(action){return Number(bindings.pressed(action));}
function move(action=0){
    if(!state||settings.isOpen())return;
    const x=held('steer_right')-held('steer_left'),z=held('walk_forward')-held('walk_back');
    if(state.space){
        const vertical=state.space===1?held('jump')-held('crouch'):0;
        const direction=new Vector3(x,vertical,-z).normalize();
        send('I',[...direction.toArray(),0,0,-1,0,0,0].join(' '),true);
        return;
    }
    if(requests.actions.has(action)){send('J',String(action));return;}
    const up=new Vector3(...state.player.p).normalize();
    const forward=(heading?.clone()??new Vector3(...state.player.f)).projectOnPlane(up).normalize();
    const side=forward.clone().cross(up);
    const direction=forward.clone().multiplyScalar(z).addScaledVector(side,x).normalize();
    const flags=held('sprint')+2*held('crouch')+4*held('secondary_action')+32*held('primary_action');
    send('I',[...direction.toArray(),...forward.toArray(),flags,action,0].join(' '),action===0);
}
function stop(reason){
    poses.clear();remoteBuffers.clear();actorCache.clear();combatCache.clear();reliableTicks.clear();
    const old=socket;socket=null;
    if(old)old.close();
    clearInterval(timer);clearTimeout(joinTimeout);cancelAnimationFrame(raf);
    draw?.dispose();draw=null;state=null;map=null;bindings?.clear();sequence=0;requests=null;heading=null;items=[];facilities=[];
    rules=null;rulesWarning='';
    if(settings?.isOpen())$('input-settings').close();
    controls.hidden=true;login.hidden=false;login.querySelector('button').disabled=false;
    status.textContent=reason;
}
function render(now){
    if(!draw)return;
    if(state.space){
        draw(state,Math.min(.06,(now-lastFrame)/1000));
        lastFrame=now;raf=requestAnimationFrame(render);
        return;
    }
    // 按服务器时间播放远端位置；收包间隔大于缓冲时回到世界快照。
    for(const actor of state.animals){
        const samples=remoteBuffers.get(actor.id);
        if(!samples?.length)continue;
        const newest=samples.at(-1);
        if(now-newest.arrival>250)continue;
        const interval=samples.length>1?(newest.tick-samples.at(-2).tick)*20:100;
        const target=newest.tick+(now-newest.arrival-Math.max(100,Math.min(240,interval)))/20;
        while(samples.length>2&&samples[1].tick<=target)samples.shift();
        if(samples.length<2)continue;
        const [a,b]=samples;
        const alpha=Math.max(0,Math.min(1,(target-a.tick)/(b.tick-a.tick)));
        const blend=index=>a.motion[index].map((x,i)=>x+(b.motion[index][i]-x)*alpha);
        actor.p=new Vector3(...blend(1)).normalize().toArray();
        actor.f=new Vector3(...blend(2)).normalize().toArray();
        const fighter=state.combat_actors.get(actor.id);
        if(fighter)fighter.world_origin=blend(3);
    }
    heading=draw(state,Math.min(.06,(now-lastFrame)/1000),now/1000).heading;
    lastFrame=now;raf=requestAnimationFrame(render);
}
function recordMotion(id,msg){
    const samples=remoteBuffers.get(id)??[];
    if(samples.length&&samples.at(-1).tick>=msg.tick)return;
    samples.push({...msg,arrival:performance.now()});
    if(samples.length>20)samples.shift();
    remoteBuffers.set(id,samples);
}
function scope(packet){return [packet.universe_id,packet.instance_id,packet.epoch].join(' ');}
function receiveMotion(msg){
    const row=msg.motion,id=row[0];
    if(state?.space||state?.scope!==scope(msg)||msg.tick<=(reliableTicks.get(id)??-1)||msg.tick<=(poses.get(id)?.tick??-1))return;
    const a=id===state.player.id?state.player:state.animals.find(a=>a.id===id);
    if(!a)return;
    poses.set(id,msg);
    if(a!==state.player){
        recordMotion(id,msg);
    }
    a.p=row[1];a.f=row[2];
    const fighter=state.combat_actors.get(id);
    if(fighter)fighter.world_origin=row[3];
    if(a===state.player)state.height=row[4];
}
function beginDrawing(){
    refreshInputHint();
    controls.hidden=false;login.hidden=true;clearTimeout(joinTimeout);
    timer=setInterval(move,50);lastFrame=performance.now();raf=requestAnimationFrame(render);
}
const spaceNames=['地表','太空','室内','副本'];
function receive(packet,art){
    requests.receive(packet);
    if(!socket)return;
    if(state && state.scope!==scope(packet)){
        clearInterval(timer);cancelAnimationFrame(raf);
        draw.dispose();draw=null;heading=null;bindings.clear();
        items=[];$('items').replaceChildren();
    }
    if(packet.destinations){
        const choices=packet.destinations.map(p=>new Option('星球 '+p.id,p.id+' 0'));
        for(const route of packet.routes){
            const name=route.scene_kind?spaceNames[route.scene_kind]:'星球 '+route.planet_id+' 分线';
            choices.push(new Option(name+' · '+route.instance_id,'0 '+route.instance_id));
        }
        $('destinations').replaceChildren(...choices);
        $('destinations').value=packet.routes.some(r=>r.instance_id===packet.instance_id)?
            '0 '+packet.instance_id:packet.planet_id+' 0';
        controls.classList.toggle('space',!!packet.scene_kind);
        map=null;facilities=[];
    }
    if(packet.map||packet.destinations){actorCache.clear();combatCache.clear();reliableTicks.clear();poses.clear();remoteBuffers.clear();}
    if(!rules||packet.live_rules||packet.map)syncRules(packet,art);
    if(packet.scene_kind){
        state={scope:scope(packet),universe_id:packet.universe_id,instanceId:packet.instance_id,epoch:packet.epoch,
            space:packet.scene_kind,self:packet.self,residents:packet.residents};
        if(!draw){draw=createCartesianView(canvas,state.space);beginDrawing();}
        status.textContent=spaceNames[state.space]+' '+state.instanceId+' · '+packet.online_count+' 人'+(packet.result?' · 操作未完成':'');
        if(requests.notice)status.textContent+=' · '+requests.notice;
        if(rulesWarning)status.textContent+=' · '+rulesWarning;
        return;
    }
    for(const id of packet.left){
        actorCache.delete(id);combatCache.delete(id);reliableTicks.delete(id);poses.delete(id);remoteBuffers.delete(id);
    }
    for(const fighter of packet.combat)combatCache.set(fighter.id,fighter);
    for(const actor of packet.actors){
        const [id,p,f]=actor;
        actorCache.set(id,actor);reliableTicks.set(id,packet.tick);
        if(id!==packet.self)recordMotion(id,{tick:packet.tick,motion:[id,p,f,combatCache.get(id)?.world_origin??[0,0,0]]});
    }
    for(const [id,msg] of poses){
        if(msg.tick<=reliableTicks.get(id)||!packet.players.includes(id)){poses.delete(id);continue;}
        const a=packet.actors.find(a=>a[0]===id),f=packet.combat.find(f=>f.id===id);
        if(a&&f){a[1]=msg.motion[1];a[2]=msg.motion[2];f.world_origin=msg.motion[3];f.height_m=msg.motion[4];}
    }
    map=packet.map??map;
    if(!map||map.width*map.height!==map.terrain.length)throw Error('服务器地图版本不匹配');
    const kinds=['player','rabbit','beast'],modes=['idle','windup','charge','recover','stunned','flee','rest','chase','return'];
    const actors=Array.from(actorCache.values(),([id,p,f,kind,mode,hp])=>({id,p,f,kind:kinds[kind],mode:modes[mode],hp}));
    const player=actors.find(a=>a.id===packet.self);
    const combat=new Map(Array.from(combatCache.values(),row=>[row.id,{...row,height:row.height_m,evade:row.evade_direction,
        duration:row.duration_s,elapsed:row.elapsed_s,
        equipment_visuals:row.gears.filter((id,i)=>id&&(i!==1||!map.visuals[row.gears[0]][1])).map(id=>map.visuals[id][0])}]));
    const own=combat.get(player.id);
    state={scope:scope(packet),instanceId:packet.instance_id,epoch:packet.epoch,organization:packet.organization??{},universe_id:packet.universe_id,tick:packet.tick,player,animals:actors.filter(a=>a!==player),combat_actors:combat,radius:map.radius,
        universe:{current_planet_id:map.planet_id},planet:{planet_type_id:map.planet_type_id,style:map.style,weather:packet.weather},height:own.height,stance:own.stance,
        estate:{day_fraction:packet.day,resources:map.resources.map(([p,kind,,id],i)=>({id,p,kind,ready:packet.resources[i]})),
            buildings:packet.buildings.map(([id,kind,p,f])=>({id,kind,p,f}))},
        bushes:packet.bushes.map(([p,ready,id])=>({id,p,ready})),arrows:packet.arrows.map(([id,p,direction])=>({id,p,direction}))};
    if(!draw){
        const terrain={width:map.width,height:map.height,heights:map.terrain.map(x=>x[0]),surfaces:map.terrain.map(x=>x[1])};
        draw=createView(canvas,state,terrain,art,packet.destinations,rules,map.scenery.map(([p,kind,radius_m])=>({p,kind,radius_m})));
        beginDrawing();
    }
    const selected=$('items').value;
    if(JSON.stringify(items)!==JSON.stringify(packet.items)){
        items=packet.items;
        $('items').replaceChildren(...items.map(([id,,name,count])=>new Option(name+' ×'+count,id)));
        if(items.some(x=>String(x[0])===selected))$('items').value=selected;
    }
    facilities=packet.facilities??[];refreshFacilities();
    $('org-state').textContent='组织 '+(state.organization.id??0)+' · 权限 '+(state.organization.rights??0)+' · 邀请 '+(state.organization.invite??0);
    status.textContent='星球 '+packet.planet_id+' · 实例 '+packet.instance_id+' · 玩家 '+packet.player_id+' · 本实例 '+packet.online_count+' 人 · 生命 '+player.hp+' · 金币 '+packet.gold;
    if(requests.notice)status.textContent+=' · '+requests.notice;
    if(rulesWarning)status.textContent+=' · '+rulesWarning;
    if(packet.result===8)status.textContent+=' · 无法前往所选目的地';
}
let joinTimeout=0;
login.onsubmit=async event=>{
    event.preventDefault();
    if(socket)return;
    login.querySelector('button').disabled=true;
    try{
        const nameBytes=new TextEncoder().encode($('character-name').value.trim());
        if(!nameBytes.length||nameBytes.length>64)throw Error('请输入角色名，最多 64 个 UTF-8 字节');
        const profile='nautilus.identity.'+Array.from(nameBytes,byte=>byte.toString(16).padStart(2,'0')).join('');
        requests=new SessionRequests(profile,(scope,kind,args,serial,continuous=false)=>{
            const command=++sequence;
            socket.send(scope,command,kind,args,serial,continuous);
            return command;
        });
        let loginKey=localStorage.getItem(profile);
        if(!loginKey){loginKey=Array.from(crypto.getRandomValues(new Uint8Array(32)),byte=>byte.toString(16).padStart(2,'0')).join('');localStorage.setItem(profile,loginKey);}
        if(!/^[0-9a-f]{64}$/.test(loginKey))throw Error('角色登录凭证损坏，请恢复本地档案');
        const url=new URL($('address').value);
        if(!['ws:','wss:'].includes(url.protocol)||(secure&&url.protocol!=='wss:'))throw Error('请填写可用的 WebSocket 地址');
        const [art,ice]=await visualAssets;
        status.textContent='正在加入世界…';
        joinTimeout=setTimeout(()=>stop('连接超时，请检查地址和加入码'),10000);
        socket=connectWorld(url,$('ticket').value.toLowerCase(),loginKey,
            packet=>receive(packet,art),receiveMotion,reason=>stop('连接已断开 · '+reason),ice);
    }catch(error){stop(error.message);}
};
$('travel').onclick=()=>send('V',state.universe_id+' '+$('destinations').value);
$('leave').onclick=()=>stop('已离开世界');
$('equip').onclick=()=>{
    const row=items.find(x=>String(x[0])===$('items').value);
    if(row&&row[5]>=0)send('E',row[0]+' '+row[5]);
};
const chosenFacility=()=>facilities.find(row=>String(row.id)===$('facility').value);
const chosenJob=f=>(f?.jobs??[]).find(j=>String(j.id)===$('production-job').value);
function replaceOptions(select,rows){
    const value=select.value;
    if([...select.options].map(o=>o.value+' '+o.text).join('\n')===rows.map(r=>r[0]+' '+r[1]).join('\n'))return;
    select.replaceChildren(...rows.map(([id,name])=>new Option(name,id)));
    if(rows.some(r=>String(r[0])===value))select.value=value;
}
function refreshFacilities(){
    replaceOptions($('build-kind'),(map?.build_catalog??[]).map(row=>[row.kind,row.name]));
    replaceOptions($('facility'),facilities.map(row=>[row.id,row.name+' #'+row.id]));
    const f=chosenFacility(),rights=f?.permissions??0,capability=f?.capability??0,phase=f?.phase??-1;
    $('facility-state').textContent=f?'归属 '+(f.scope===2?f.organization:f.owner)+' · '+['公共','私人','组织'][f.scope]+(capability===2?' · '+(['待生产','生产中','可领取','排队'][phase]??''): ''):'靠近建筑后可操作';
    replaceOptions($('production-job'),(f?.jobs??[]).map(j=>[j.id,'#'+j.id+' · '+['','生产中','可领取','排队'][j.phase]+' ×'+j.output_count]));
    const job=chosenJob(f);
    replaceOptions($('stored'),(f?.items??[]).map(x=>[x[0],x[2]+' ×'+x[3]]));
    for(const button of controls.querySelectorAll('[data-facility]')){
        const op=Number(button.dataset.facility);
        button.disabled=!({1:capability===1&&(rights&2),2:capability===1&&(rights&4)&&$('stored').options.length,
            3:capability===2&&f?.job_count<f?.job_capacity&&(rights&25)===25,4:capability===2&&job?.claimable,
            8:rights&32,9:rights&64,10:(rights&64)&&f?.scope===1,11:job?.cancellable,12:(rights&64)&&f?.level<f?.max_level}[op]);
    }
}
for(const button of controls.querySelectorAll('[data-org]'))button.onclick=()=>{
    if(!state)return;
    const op=Number(button.dataset.org),target=op===3?state.organization.invite:Number($('org-target').value)||0;
    send('O',[op,target,Number($('org-rights').value)||0].join(' '));
};
$('facility').onchange=refreshFacilities;
$('production-job').onchange=refreshFacilities;
$('craft').onclick=()=>send('C',$('build-kind').value);
$('build').onclick=()=>send('B',[$('build-kind').value,$('placement-scope').value].join(' '));
for(const button of controls.querySelectorAll('[data-facility]'))button.onclick=()=>{
    const f=chosenFacility();if(!f)return;
    const op=Number(button.dataset.facility),id=f.id;
    if(op===12)return send('L',[id,f.revision].join(' '));
    if(op===8)return send('R',String(id));
    if(op===9)return send('P',[id,$('asset-scope').value,f.revision].join(' '));
    if(op===10)return send('G',[id,$('asset-member').value,$('asset-rights').value,f.revision].join(' '));
    const item=op===1?$('items').value:op===2?$('stored').value:[4,11].includes(op)?chosenJob(f)?.id??0:0;
    const count=op<=2?Number($('transfer-amount').value):0;
    if(op<=2&&(!item||!Number.isInteger(count)||count<1||count>999))return;
    send('F',[id,op===11?8:op,item,count].join(' '));
};
for(const b of controls.querySelectorAll('[data-act]'))b.onclick=()=>move(Number(b.dataset.act));
function clearInput(){bindings?.clear();send('X');}
function refreshInputHint(){
    if(!state)return;
    const key=action=>bindings.current[action][0]?.replace(/^(Key|Digit)/,'')??'—';
    const movement=['walk_forward','steer_left','walk_back','steer_right'].map(key).join(' ')+' 移动';
    const slots=['quickslot_1','quickslot_2','quickslot_3','quickslot_4'].map(key).join(' ');
    $('input-hint').textContent=movement+(state.space===1?' · '+key('jump')+' 上升 · '+key('crouch')+' 下降':
        state.space?'':' · 拖动环视 · '+key('jump')+' 跳跃 · '+slots+' 换装');
}
function shortcut(action){
    if(action==='settings')return settings.open();
    if(action==='star_map')return $('destinations').focus();
    if(state.space)return;
    if(action==='inventory')$('items').focus();
    if(action==='shop')controls.querySelector('[data-act="7"]').focus();
    if(action==='home'){
        const home=$('craft').closest('details');
        home.open=!home.open;
    }
    if(action==='overview')draw.overview();
    if(action==='surface_view')draw.home();
}
function syncRules(packet,art){
    function checkBuildings(presentation){
        for(const row of (packet.map??map)?.build_catalog??[]){
            if(!Object.hasOwn(presentation.buildings,row.kind))throw Error('缺少建筑 '+row.kind+' 的外观');
        }
    }
    let next;
    try{
        next=readLiveRules(packet,rules);
        if(packet.map||next.presentation!==rules?.presentation)checkBuildings(next.presentation);
        if(next.presentation!==rules?.presentation)art?.applyPresentation(next.presentation.assets.bindings);
    }catch(error){
        if(!rules)throw error;
        if(packet.map)checkBuildings(rules.presentation);
        rulesWarning='沿用上次配置 · '+error.message;
        return;
    }
    if(next===rules)return;
    rulesWarning='';
    // 太空和室内没有地表视图，回到地表时用会话内最新配置创建。
    if(next.presentation!==rules?.presentation)draw?.applyPresentation?.(next.presentation);
    if(next.camera!==rules?.camera)draw?.applyCamera?.(next.camera);
    if(next.bindings!==bindings){
        if(draw&&bindings.held.size)clearInput();
        bindings=next.bindings;
        input=createControls(bindings,move,shortcut);
        if(settings)settings.replaceBindings(bindings);
        else{
            settings=bindSettings(bindings,clearInput,refreshInputHint);
            $('settings').onclick=settings.open;
        }
        refreshInputHint();
    }
    rules=next;
}
window.addEventListener('keydown',e=>{
    if(!state||settings.isOpen()||['SELECT','INPUT','TEXTAREA'].includes(e.target.tagName)||e.metaKey)return;
    if(input.down(e.code,e.repeat))e.preventDefault();
});
window.addEventListener('keyup',e=>input?.up(e.code));
window.addEventListener('blur',clearInput);
canvas.oncontextmenu=e=>e.preventDefault();
canvas.onpointerdown=e=>{
    if(!state||settings.isOpen())return;
    canvas.focus();
    const star=!state.space&&e.button===0&&draw?.pickPlanet(e.clientX,e.clientY);
    if(star){send('V',state.universe_id+' '+star+' 0');return;}
    canvas.setPointerCapture(e.pointerId);
    if(e.pointerType==='mouse'&&input.down(mouseKeys[e.button]))e.preventDefault();
};
canvas.onpointerup=e=>{
    if(!canvas.hasPointerCapture(e.pointerId))return;
    if(e.pointerType==='mouse')input.up(mouseKeys[e.button]);
};
canvas.onpointercancel=clearInput;
canvas.onpointermove=e=>{
    if(draw&&!state.space&&e.pointerType==='mouse'&&canvas.hasPointerCapture(e.pointerId))draw.rotate(e.movementX,e.movementY);
};
