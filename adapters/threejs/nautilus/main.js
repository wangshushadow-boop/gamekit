import {createView} from './view.js';
import {loadArt} from './art.js';
import './nautilus-client.js';
import {choosePlanet} from './planet-menu.js';
import {styles} from './planet-view.js';
import {bindStarMap} from './star-map.js';

async function start(){
    const key='nautilus.universe.v1',legacyKey='nautilus.island.v1';
    const wasm=await createNautilusModule();
    let raw=null,legacy=null,warning='',writable=true;
    try{raw=localStorage.getItem(key);if(!raw){const old=localStorage.getItem(legacyKey);if(old)legacy=JSON.parse(old);}}
    catch{warning='存档读取失败，本次游玩不会覆盖原存档。';writable=false;}
    const validId=x=>typeof x==='string'&&/^[1-9][0-9]{0,19}$/.test(x)&&BigInt(x)<=0xffffffffffffffffn;
    const playerId=validId(legacy?.player_id)?BigInt(legacy.player_id):1n;
    let seed=1,style=0,planetId=validId(legacy?.planet_id)?BigInt(legacy.planet_id):1n;
    if(!raw&&!legacy&&writable){
        ({seed,style}=await choosePlanet());
        planetId=BigInt(crypto.getRandomValues(new Uint32Array(1))[0])+2n;
    }else if(legacy?.version===4&&Number.isInteger(legacy.seed)&&legacy.seed>=0&&legacy.seed<=0xffffffff&&[0,1,2,3,4].includes(legacy.style)){
        seed=legacy.seed;style=legacy.style;
    }
    const game=new NautilusClient(wasm,seed,playerId,planetId,style,true);
    const canvas=document.querySelector('canvas'),stats=document.querySelector('#stats'),message=document.querySelector('#message');
    try{if(raw)game.restoreUniverse(raw);else if(legacy)game.restore(legacy);}
    catch{writable=false;warning='存档读取失败，本次游玩不会覆盖原存档。';}
    let state=game.snapshot();
    const status=document.querySelector('#art-status');
    let art=null;
    try{art=await loadArt();status.textContent='方案 B · '+art.count+'/'+art.total+' 模型'+(art.failed.length?' · 失败：'+art.failed.join(', '):'');}
    catch(error){status.textContent='美术未加载，使用占位模型';console.warn(error);}
    const draw=createView(canvas,state,game.terrain(),art);
    function store(){
        if(!writable)return false;
        try{localStorage.setItem(key,game.saveUniverse());return true;}
        catch{warning='浏览器未能保存本次进度。';return false;}
    }
    // 保留旧 v1–v4 单星球存档，不覆盖。切换场景前完成原子存档，失败则回滚。
    if(!raw)store();
    const starMap=bindStarMap(game,(id,action)=>{
        if(!writable)throw Error('当前存档只读，无法迁移星球。');
        game.pause();
        const before=game.saveUniverse();
        game.travel(id,action);
        if(!store()){game.restoreUniverse(before);throw Error('宇宙存档失败，已回滚旅行。');}
        location.reload();
    },text=>{warning=text;document.querySelector('#star-info').textContent=text;});
    const held=new Set();
    const heldKeys=new Set(['w','a','s','d','shift','control','g']);
    const actions={e:'interact',r:'plant',' ':'jump'},codes={interact:1,plant:2,attack:3,jump:4,buyBerry:5,sellBerry:6,buySeed:7,buyTool:8,equipTool:9,gatherWood:10,gatherStone:11,craftBench:12,craftCabin:13,placeBench:14,placeCabin:15,removeBuilding:16};
    let dirty=false,walk=0;
    function input(action=0){
        walk=Number(held.has('w'))-Number(held.has('s'));
        const steer=Number(held.has('d'))-Number(held.has('a'));
        const flags=Number(held.has('shift'))+2*Number(held.has('control'))+4*Number(held.has('g'));
        game.input(walk,steer,flags,action);
    }
    function act(action){if(starMap.isOpen())return;try{input(codes[action]);dirty=true;}catch(e){warning=e.message;}}
    for(const action of Object.keys(codes))document.getElementById(action).onclick=()=>act(action);
    canvas.addEventListener('mousedown',e=>{if(e.button===0&&!held.has('g'))act('attack');e.preventDefault();});
    window.addEventListener('keydown',e=>{
        const key=e.key.toLowerCase();
        if(e.metaKey||e.altKey)return;
        if(heldKeys.has(key)){e.preventDefault();held.add(key);}
        if(actions[key]){e.preventDefault();if(!e.repeat)act(actions[key]);}
    });
    window.addEventListener('keyup',e=>held.delete(e.key.toLowerCase()));
    window.addEventListener('blur',()=>held.clear());
    for(const button of document.querySelectorAll('[data-key]')){
        button.onpointerdown=e=>{button.setPointerCapture(e.pointerId);held.add(button.dataset.key);};
        button.onlostpointercapture=()=>held.delete(button.dataset.key);
    }
    window.addEventListener('pagehide',store);
    let previous=performance.now(),lastSave=previous,previousRender=previous;
    document.addEventListener('visibilitychange',()=>{
        previous=performance.now();game.pause();held.clear();dirty=false;walk=0;
        if(document.hidden)store();
    });
    // 平台只提供实际经过时间；固定步、补算、输入队列和游戏更新均属于 C++。
    const timer=setInterval(()=>{
        if(document.hidden||starMap.isOpen()){previous=performance.now();held.clear();walk=0;return;}
        try{
            const now=performance.now(),elapsed=now-previous;previous=now;
            input();
            if(game.update(elapsed)>0){state=game.snapshot();if(dirty){store();dirty=false;}}
            if(now-lastSave>3000){store();lastSave=now;}
        }catch(e){clearInterval(timer);warning='模拟停止 · '+e.message;}
    },10);
    function frame(now){
        const dt=Math.min((now-previousRender)/1000,.06);previousRender=now;
        draw(state,dt,now/1000,walk);
        stats.textContent='生命 '+state.player.hp+'　浆果 '+state.berries+'　亲密 '+state.friendship+'　金币 '+state.shop.gold+'　种子 '+state.shop.seeds;
        const shop=state.shop;
        document.getElementById('shop-info').textContent=(shop.shop_near?'可交易':'请靠近家园')+' · 商店金币 '+shop.merchant_gold+' · 浆果库存 '+shop.merchant_berries+' · 种子库存 '+shop.merchant_seeds+' · 攻击 '+state.player.attack;
        for(const [id,label,disabled] of [
            ['buyBerry','买浆果 '+shop.berry_buy_price,!shop.shop_near||!shop.merchant_berries||shop.gold<shop.berry_buy_price],
            ['sellBerry','卖浆果 +'+shop.berry_sell_price,!shop.shop_near||!state.berries||shop.merchant_gold<shop.berry_sell_price],
            ['buySeed','买种子 '+shop.seed_price,!shop.shop_near||!shop.merchant_seeds||shop.gold<shop.seed_price],
            ['buyTool','买钢制工具 '+shop.tool_price,!shop.shop_near||shop.tool_owned||!shop.merchant_tool_stock||shop.gold<shop.tool_price],
            ['equipTool',shop.tool_equipped?'已穿戴钢制工具':'穿戴钢制工具',!shop.tool_owned||shop.tool_equipped]
        ]){const button=document.getElementById(id);button.textContent=label;button.disabled=!!disabled;}
        const estate=state.estate;
        const minute=Math.floor(estate.day_fraction*1440),timeText=String(Math.floor(minute/60)).padStart(2,'0')+':'+String(minute%60).padStart(2,'0');
        const planet=state.planet,weather=['晴朗','下雨','风沙','降雪','雾','风暴'][planet.weather];
        document.getElementById('planet-info').textContent=styles[planet.style]+' · '+timeText+' · '+weather+' '+state.climate.temperature_c.toFixed(1)+'°C · 风 '+state.climate.wind_mps.toFixed(1)+' m/s · '+(state.universe.home_planet_id===state.universe.current_planet_id?'家园':'访客');
        const discoveries=['浆果','木材','石料','绒耳兔','壳角兽','水系','山脉'];
        document.getElementById('collection-summary').textContent='探索图鉴 '+discoveries.filter((_,i)=>planet.collection_mask&(1<<i)).length+'/7';
        document.getElementById('collection-info').textContent=discoveries.map((name,i)=>(planet.collection_mask&(1<<i))?name:'未发现').join(' · ');
        document.getElementById('home-info').textContent='木材 '+estate.wood+' · 石料 '+estate.stone+' · 长椅 '+estate.benches+' · 小屋 '+estate.cabins+' · 已摆放 '+estate.building_count;
        for(const [id,label,disabled] of [
            ['craftBench','长椅：木 '+estate.bench_wood,!shop.shop_near||estate.wood<estate.bench_wood],
            ['craftCabin','小屋：木 '+estate.cabin_wood+' 石 '+estate.cabin_stone,!shop.shop_near||estate.wood<estate.cabin_wood||estate.stone<estate.cabin_stone],
            ['placeBench','摆放长椅',!estate.benches||state.universe.home_planet_id!==state.universe.current_planet_id],['placeCabin','摆放小屋',!estate.cabins||state.universe.home_planet_id!==state.universe.current_planet_id],
            ['removeBuilding','收回附近建筑',!estate.building_count||state.universe.home_planet_id!==state.universe.current_planet_id]
        ]){const button=document.getElementById(id);button.textContent=label;button.disabled=!!disabled;}
        document.getElementById('plant').disabled=state.universe.home_planet_id!==state.universe.current_planet_id;
        message.textContent=warning||state.message;
        requestAnimationFrame(frame);
    }
    requestAnimationFrame(frame);
}
start().catch(e=>{document.querySelector('#message').textContent='着陆失败 · '+e.message;});
