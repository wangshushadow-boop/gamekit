import {motionChannel} from './motion-channel.js';
import {Vector3} from '../vendor/three.module.js';
import {createView} from './view.js';
import {loadArt} from './art.js';
import {loadCameraConfig} from './camera.js';

const $=id=>document.getElementById(id);
const login=$('login'),controls=$('controls'),status=$('status'),canvas=$('world-canvas');
const secure=location.protocol==='https:';
$('address').value=secure?'wss://'+location.host+'/nautilus-ws':'ws://'+location.hostname+':28780';
const visualAssets=Promise.all([loadCameraConfig(),loadArt().catch(()=>null)]);
const keys=new Set();
let socket=null,state=null,draw=null,map=null,sequence=0,timer=0,lastFrame=0,raf=0;
let heading=null,items=[],facilities=[],assetPending=0,profileKey='',assetNotice='';
const assetCommands=new Set(['K','W','E','U','M','P','G','F','C','B','R','J','O','L']);

let realtime=null;
const poses=new Map(),remoteBuffers=new Map();
const actorCache=new Map(),combatCache=new Map(),reliableTicks=new Map();
// 世界 UUID 与本地身份隔离待确认请求；只有明确回执才清除。
function pendingKey(){return profileKey+'.'+state.worldId+'.pending';}
function sendPending(record){
    assetPending=record.serial;
    socket.send([state.scope,'Q',++sequence,record.serial,record.kind,record.args].join(' ').trim());
}
function restorePending(){
    try{
        const raw=localStorage.getItem(pendingKey());if(!raw)return;
        const record=JSON.parse(raw);
        if(record.worldId!==state.worldId||record.universeId!==state.universe_id||record.sceneId!==state.sceneId||
           !Number.isSafeInteger(record.serial)||record.serial<1||record.serial>state.assetSeq+1||
           !assetCommands.has(record.kind)||typeof record.args!=='string'){
            assetPending=-1;assetNotice='待确认档案与当前场景不匹配，请核对原世界';return;
        }
        sendPending(record);
    }catch(error){assetPending=-1;assetNotice='无法读取待确认档案：'+error.message;}
}
function send(kind,args='',continuous=false){
    if(!state||socket?.readyState!==WebSocket.OPEN)return;
    const asset=assetCommands.has(kind);
    if((asset||kind==='V')&&assetPending){status.textContent='等待上次资产事务确认';return;}
    if(asset){
        const record={worldId:state.worldId,universeId:state.universe_id,sceneId:state.sceneId,serial:state.assetSeq+1,kind,args:String(args)};
        try{localStorage.setItem(pendingKey(),JSON.stringify(record));}
        catch(error){status.textContent='无法持久化待确认事务，未发送';return;}
        sendPending(record);return;
    }
    const line=(state.scope+' '+kind+' '+(++sequence)+' '+args).trim();
    if(!continuous||!realtime?.send(line))socket.send(line);
}
function held(...codes){return Number(codes.some(code=>keys.has(code)));}
function move(action=0){
    if(!state)return;
    if(action===1||action===2||(action>=5&&action<=17)){send('J',String(action));return;}
    const up=new Vector3(...state.player.p).normalize();
    const forward=(heading?.clone()??new Vector3(...state.player.f)).projectOnPlane(up).normalize();
    const side=forward.clone().cross(up);
    const direction=forward.clone().multiplyScalar(held('KeyW','ArrowUp')-held('KeyS','ArrowDown'))
        .addScaledVector(side,held('KeyD','ArrowRight')-held('KeyA','ArrowLeft')).normalize();
    const flags=held('ShiftLeft','ShiftRight')+2*held('ControlLeft','ControlRight')+4*held('MouseRight','KeyG')+32*held('MouseLeft');
    send('I',[...direction.toArray(),...forward.toArray(),flags,action,0].join(' '),action===0);
}
function stop(reason){
    realtime?.close();realtime=null;poses.clear();remoteBuffers.clear();actorCache.clear();combatCache.clear();reliableTicks.clear();
    const old=socket;socket=null;
    if(old)old.close();
    clearInterval(timer);clearTimeout(joinTimeout);cancelAnimationFrame(raf);
    draw?.dispose();draw=null;state=null;map=null;keys.clear();sequence=0;assetPending=0;assetNotice='';heading=null;items=[];facilities=[];
    controls.hidden=true;login.hidden=false;login.querySelector('button').disabled=false;
    status.textContent=reason;
}
function render(now){
    if(!draw)return;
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
function scope(packet){return [packet.universe_id,packet.scene_id,packet.epoch].join(' ');}
function receive(packet,config,art){
    if(packet.motion){
        if(state?.scope===scope(packet)&&state.player.id===packet.motion[0]){
            const [,p,f,origin,height]=packet.motion;
            Object.assign(state.player,{p,f});state.height=height;
            state.combat_actors.get(state.player.id).world_origin=origin;
        }
        return;
    }
    if(packet.realtime&&window.RTCPeerConnection){
        try{realtime=motionChannel(socket,packet.realtime,msg=>{
            const row=msg.motion,id=row[0];
            if(state?.scope!==scope(msg)||msg.tick<=(reliableTicks.get(id)??-1)||msg.tick<=(poses.get(id)?.tick??-1))return;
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
        });}catch{realtime=null;}
    }
    if(state && state.scope!==scope(packet)){
        clearInterval(timer);cancelAnimationFrame(raf);
        draw.dispose();draw=null;heading=null;keys.clear();
        items=[];$('items').replaceChildren();
    }
    if(packet.destinations){
        $('destinations').replaceChildren(...packet.destinations.map(p=>new Option('星球 '+p.id,p.id)));
        $('destinations').value=String(packet.planet_id);
    }
    if(packet.map){actorCache.clear();combatCache.clear();reliableTicks.clear();poses.clear();remoteBuffers.clear();}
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
    const first=!state;
    state={scope:scope(packet),worldId:String(packet.world_id),sceneId:packet.scene_id,assetSeq:Number(packet.asset_seq??0),organization:packet.organization??{},universe_id:packet.universe_id,tick:packet.tick,player,animals:actors.filter(a=>a!==player),combat_actors:combat,radius:map.radius,
        universe:{current_planet_id:map.planet_id},planet:{style:map.style,weather:packet.weather},height:own.height,stance:own.stance,
        estate:{day_fraction:packet.day,resources:map.resources.map(([p,kind],i)=>({p,kind,ready:packet.resources[i]})),
            buildings:packet.buildings.map(([id,kind,p,f])=>({id,kind,p,f}))},
        bushes:packet.bushes.map(([p,ready])=>({p,ready})),arrows:packet.arrows.map(([id,p,direction])=>({id,p,direction}))};
    if(!draw){
        const terrain={width:map.width,height:map.height,heights:map.terrain.map(x=>x[0]),surfaces:map.terrain.map(x=>x[1])};
        draw=createView(canvas,state,terrain,art,packet.destinations,config,map.scenery.map(([p,kind,radius_m])=>({p,kind,radius_m})));
        controls.hidden=false;login.hidden=true;clearTimeout(joinTimeout);
        timer=setInterval(move,50);lastFrame=performance.now();raf=requestAnimationFrame(render);
    }
    const selected=$('items').value;
    if(JSON.stringify(items)!==JSON.stringify(packet.items)){
        items=packet.items;
        $('items').replaceChildren(...items.map(([id,,name,count])=>new Option(name+' ×'+count,id)));
        if(items.some(x=>String(x[0])===selected))$('items').value=selected;
    }
    if(first)restorePending();
    if(assetPending>0&&Number(packet.asset_reply_seq??0)===assetPending){
        try{localStorage.removeItem(pendingKey());assetPending=0;assetNotice='资产事务结果 '+packet.asset_reply_result;}
        catch(error){assetPending=-1;assetNotice='事务已确认，但待确认档案清理失败';}
    }
    facilities=packet.facilities??[];refreshFacilities();
    $('org-state').textContent='组织 '+(state.organization.id??0)+' · 权限 '+(state.organization.rights??0)+' · 邀请 '+(state.organization.invite??0);
    status.textContent='星球 '+packet.planet_id+' · 玩家 '+packet.player_id+' · 本星球 '+packet.online_count+' 人 · 生命 '+player.hp+' · 金币 '+packet.gold;
    if(assetNotice)status.textContent+=' · '+assetNotice;
    if(packet.result===8)status.textContent+=' · 无法前往所选星球';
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
        profileKey=profile;
        let loginKey=localStorage.getItem(profile);
        if(!loginKey){loginKey=Array.from(crypto.getRandomValues(new Uint8Array(32)),byte=>byte.toString(16).padStart(2,'0')).join('');localStorage.setItem(profile,loginKey);}
        if(!/^[0-9a-f]{64}$/.test(loginKey))throw Error('角色登录凭证损坏，请恢复本地档案');
        const url=new URL($('address').value);
        if(!['ws:','wss:'].includes(url.protocol)||(secure&&url.protocol!=='wss:'))throw Error('请填写可用的 WebSocket 地址');
        const [config,art]=await visualAssets;
        const ws=new WebSocket(url);socket=ws;ws.binaryType='arraybuffer';
        status.textContent='正在加入世界…';
        joinTimeout=setTimeout(()=>stop('连接超时，请检查地址和加入码'),10000);
        const decoder=new TextDecoder();let buffer='';
        ws.onopen=()=>ws.send('JOIN2 '+$('ticket').value.toLowerCase()+' '+loginKey);
        ws.onmessage=({data})=>{
            if(socket!==ws)return;
            try{
                if(typeof data==='string'){realtime?.signal(JSON.parse(data)).catch(()=>realtime?.close());return;}
                buffer+=decoder.decode(data,{stream:true});
                const lines=buffer.split('\n');buffer=lines.pop();
                for(const line of lines)receive(JSON.parse(line),config,art);
                if(buffer.length>1048576)throw Error('快照过大');
            }catch(error){stop('无法读取世界 · '+error.message);}
        };
        ws.onclose=()=>{if(socket===ws)stop('连接已断开，请检查服务器和加入码后重连');};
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
    const names=['','长椅','小屋','仓库','灵田','丹炉'];
    replaceOptions($('facility'),facilities.map(row=>[row.id,names[row.kind]+' #'+row.id]));
    const f=chosenFacility(),rights=f?.permissions??0,kind=f?.kind??0,phase=f?.phase??-1;
    $('facility-state').textContent=f?'归属 '+(f.scope===2?f.organization:f.owner)+' · '+['公共','私人','组织'][f.scope]+(kind===4||kind===5?' · '+(['待生产','生产中','可领取','排队'][phase]??''): ''):'靠近建筑后可操作';
    replaceOptions($('production-job'),(f?.jobs??[]).map(j=>[j.id,'#'+j.id+' · '+['','生产中','可领取','排队'][j.phase]+' ×'+j.output_count]));
    const job=chosenJob(f);
    replaceOptions($('stored'),(f?.items??[]).map(x=>[x[0],x[2]+' ×'+x[3]]));
    for(const button of controls.querySelectorAll('[data-facility]')){
        const op=Number(button.dataset.facility);
        button.disabled=!({1:kind===3&&(rights&2),2:kind===3&&(rights&4)&&$('stored').options.length,
            3:kind===4&&f?.job_count<f?.job_capacity&&(rights&25)===25,4:kind===4&&job?.claimable,5:kind===5&&f?.job_count<f?.job_capacity&&(rights&25)===25,
            6:kind===5&&job?.claimable,8:rights&32,9:rights&64,10:(rights&64)&&f?.scope===1,11:job?.cancellable,12:(rights&64)&&f?.level<f?.max_level}[op]);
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
    const item=op===1?$('items').value:op===2?$('stored').value:[4,6,11].includes(op)?chosenJob(f)?.id??0:0;
    const count=op<=2?Number($('transfer-amount').value):0;
    if(op<=2&&(!item||!Number.isInteger(count)||count<1||count>999))return;
    send('F',[id,op===11?8:op,item,count].join(' '));
};
for(const b of controls.querySelectorAll('[data-act]'))b.onclick=()=>move(Number(b.dataset.act));
const actions={KeyG:30,KeyE:1,KeyR:2,KeyQ:18,Digit1:24,Digit2:25,Digit3:26,Digit4:27,Space:28};
window.addEventListener('keydown',e=>{
    if(!state||['SELECT','INPUT','TEXTAREA'].includes(e.target.tagName)||e.metaKey)return;
    keys.add(e.code);
    if(e.code in actions&&!e.repeat){e.preventDefault();move(actions[e.code]);}
});
window.addEventListener('keyup',e=>{keys.delete(e.code);if(state&&e.code==='KeyG')move(31);if(state&&e.code==='Space'){e.preventDefault();move(4);}});
window.addEventListener('blur',()=>{keys.clear();send('X');});
canvas.oncontextmenu=e=>e.preventDefault();
canvas.onpointerdown=e=>{
    if(!state)return;
    const star=e.button===0&&draw?.pickPlanet(e.clientX,e.clientY);
    if(star){send('V',state.universe_id+' '+star);return;}
    canvas.setPointerCapture(e.pointerId);
    if(e.pointerType==='mouse'&&(e.button===0||e.button===2)){
        keys.add(e.button===0?'MouseLeft':'MouseRight');move(e.button===0?22:30);
    }
};
canvas.onpointerup=e=>{
    if(!canvas.hasPointerCapture(e.pointerId))return;
    if(e.pointerType==='mouse'&&(e.button===0||e.button===2)){
        keys.delete(e.button===0?'MouseLeft':'MouseRight');move(e.button===0?23:31);
    }
};
canvas.onpointercancel=()=>{keys.clear();send('X');};
canvas.onpointermove=e=>{
    if(draw&&e.pointerType==='mouse'&&canvas.hasPointerCapture(e.pointerId))draw.rotate(e.movementX,e.movementY);
};
