import {createView} from './view.js';
import './nautilus-client.js';

async function start(){
    const game=new NautilusClient(await createNautilusModule(),crypto.getRandomValues(new Uint32Array(1))[0]);
    const key='nautilus.island.v1';
    const canvas=document.querySelector('canvas'),stats=document.querySelector('#stats'),message=document.querySelector('#message');
    let writable=true,warning='';
    try{const raw=localStorage.getItem(key);if(raw)game.restore(JSON.parse(raw));}
    catch{writable=false;warning='存档读取失败，本次游玩不会覆盖原存档。';}
    let state=game.snapshot();
    const draw=createView(canvas,state);
    function store(){
        if(writable)try{localStorage.setItem(key,JSON.stringify(game.save()));}
        catch{writable=false;warning='浏览器未能保存本次进度。';}
    }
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
    function act(action){try{input(codes[action]);dirty=true;}catch(e){warning=e.message;}}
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
        if(document.hidden)return;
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
        document.getElementById('planet-info').textContent='星球 '+estate.planet_id+' · '+timeText;
        document.getElementById('home-info').textContent='木材 '+estate.wood+' · 石料 '+estate.stone+' · 长椅 '+estate.benches+' · 小屋 '+estate.cabins+' · 已摆放 '+estate.building_count;
        for(const [id,label,disabled] of [
            ['craftBench','长椅：木 '+estate.bench_wood,!shop.shop_near||estate.wood<estate.bench_wood],
            ['craftCabin','小屋：木 '+estate.cabin_wood+' 石 '+estate.cabin_stone,!shop.shop_near||estate.wood<estate.cabin_wood||estate.stone<estate.cabin_stone],
            ['placeBench','摆放长椅',!estate.benches],['placeCabin','摆放小屋',!estate.cabins],
            ['removeBuilding','收回附近建筑',!estate.building_count]
        ]){const button=document.getElementById(id);button.textContent=label;button.disabled=!!disabled;}
        message.textContent=warning||state.message;
        requestAnimationFrame(frame);
    }
    requestAnimationFrame(frame);
}
start().catch(e=>{document.querySelector('#message').textContent='着陆失败 · '+e.message;});
