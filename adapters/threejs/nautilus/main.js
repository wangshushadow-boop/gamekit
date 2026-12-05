import {configFiles,bindTuning} from './tuning.js';
import {createView} from './view.js';
import {loadArt} from './art.js';
import {createCombatPoseSampler} from './combat-pose.js';
import './nautilus-client.js';
import {choosePlanet} from './planet-menu.js';
import {bindStarMap} from './star-map.js';
import {loadCameraConfig} from './camera.js';
import {bindHomePanel} from './ui/home-panel.js';
import {bindLayout} from './ui/layout.js';
import {bindMouse} from './input/mouse.js';
import {bindCharacterPanel} from './ui/character-panel.js';
import {icon} from './ui/icons.js';
import {InputBindings,parse,keyboardToken,mouseKeys} from '../common/input/bindings.mjs';
import {bindSettings} from '../common/input/settings.mjs';
import {createSegmentQuery} from '../common/spatial/segment-query.mjs';
import {createMotionProvider} from '../common/spatial/surface-motion.mjs';

async function start(){
    const hud=document.querySelector('#hud'),layout=bindLayout(hud);
    for(const node of hud.querySelectorAll('[data-icon]'))node.append(icon(node.dataset.icon));
    // 开发期仅使用当前宇宙存档，不读取旧版单星球或旧开发版本的 key。
    const key='nautilus.world';
    const response=await fetch('./config/input.yaml');
    if(!response.ok)throw Error('缺少公共输入配置');
    const bindings=new InputBindings(parse(await response.text()),'nautilus.input');
    let suspend=()=>bindings.clear(), resume=()=>{};
    const settings=bindSettings(bindings,()=>suspend(),()=>resume());
    const settingsButton=document.createElement('button');settingsButton.id='input-settings-button';settingsButton.textContent='设置';
    settingsButton.style.cssText='position:fixed;right:16px;bottom:16px;z-index:1000';
    settingsButton.onclick=()=>settings.open();document.body.append(settingsButton);
    window.addEventListener('keydown',e=>{if(hud.dataset.ready!=='true'&&!settings.isOpen()&&!e.repeat&&bindings.action(keyboardToken(e.code))==='settings'){e.preventDefault();settings.open();}});
    const wasm=await createNautilusModule();
    let raw=null,warning='',writable=true;
    try{raw=localStorage.getItem(key);}
    catch{warning='无法读取存档，本次游玩不会写入存档。';writable=false;}
    const canvas=document.querySelector('#world-canvas'),stats=document.querySelector('#stats'),message=document.querySelector('#message');
    const files=configFiles(wasm.FS);
    let game;
    if(raw){
        try{game=new NautilusClient(wasm,1,1n,1n,1,false,files.start(raw));game.restoreUniverse(files.progress(raw));files.reapply(game);}
        catch{
            game?.dispose();
            if(!confirm('存档与当前开发版本不匹配或已损坏。重新开始？'))throw Error('请重新开始游戏后再进入。');
            raw=null; // 不进行迁移；成功创建新宇宙后才覆盖此 key。
            game=null;
        }
    }
    if(!game){
        const tuning=await bindTuning({files,wasm,suspend:()=>bindings.clear(),changed:()=>{}});
        const {seed,style}=await choosePlanet();
        tuning.dispose();
        const planetId=BigInt(crypto.getRandomValues(new Uint32Array(1))[0])+2n;
        game=new NautilusClient(wasm,seed,1n,planetId,style,true,files.start(null));
    }
    game.setSpatialQuery(createSegmentQuery());
    game.setMotionProvider(createMotionProvider());
    let state=game.snapshot();
    let art=null;
    try{art=await loadArt();hud.dataset.artCount=String(art.count);hud.dataset.artTotal=String(art.total);}
    catch(error){console.warn('美术未加载，使用占位模型',error);hud.dataset.artCount='0';}
    // 有真实骨架时统一使用 C++ 几何；不允许实际采样失败后静默退回数值命中。
    game.setPoseSampler(createCombatPoseSampler(art));
    const config=await loadCameraConfig();
    const draw=createView(canvas,state,game.terrain(),art,game.planets(),config,game.scenery());
    const saveIntervalMs=3000,saveBatchMs=500;
    let batchPending=false,nextSave=performance.now()+saveIntervalMs;
    // 家园、装备与调参合并写入，连续操作不延后首次请求。战斗只走周期存档。
    function requestSave(){batchPending=true;nextSave=Math.min(nextSave,performance.now()+saveBatchMs);}
    function store(){
        nextSave=performance.now()+saveIntervalMs;
        if(!writable)return false;
        try{localStorage.setItem(key,files.save(game.saveUniverse()));batchPending=false;return true;}
        catch{warning='浏览器未能保存本次进度。';return false;}
    }
    if(!raw)store();
    const homePanel=bindHomePanel(game,draw,()=>{
        state=game.snapshot();requestSave();return state;
    });
    const starMap=bindStarMap(game,(id,action)=>{
        if(!writable)throw Error('当前存档只读，无法迁移星球。');
        game.pause();const before=game.saveUniverse();
        game.travel(id,action);
        if(!store()){game.restoreUniverse(before);throw Error('宇宙存档失败，已回滚旅行。');}
        location.reload();
    },text=>{warning=text;document.querySelector('#star-info').textContent=text;});
    const actions={interact:'interact',plant:'plant',jump:'jump',dodge:'dodge',primary_action:'primaryAction'};
    const continuous=new Set(['walk_forward','walk_back','steer_left','steer_right','sprint','crouch','primary_action','secondary_action']);
    const codes={interact:1,plant:2,primaryAction:3,jump:4,buyBerry:5,sellBerry:6,buySeed:7,buyTool:8,equipTool:9,equipBasicTool:17,dodge:18,
        gatherWood:10,gatherStone:11,craftBench:12,craftCabin:13,placeBench:14,placeCabin:15,removeBuilding:16};
    let walk=0,mouse=null;
    function clearInput(){bindings.clear();walk=0;game.pause();}
    suspend=()=>{mouse?.release();clearInput();};resume=clearInput;
    const tuning=await bindTuning({files,game,bindings,draw,art,suspend,changed:()=>{state=game.snapshot();requestSave();}});
    function allowsWorldInput(){
        return !tuning.open&&!settings.isOpen()&&!starMap.isOpen()&&(!layout.isOpen()||layout.active()==='inventory');
    }
    function input(action=0){
        const placing=layout.active()==='home'&&homePanel.isPreviewing()&&!settings.isOpen()&&!tuning.open&&!starMap.isOpen();
        const active=document.hasFocus()&&(allowsWorldInput()||placing);
        walk=active?Number(bindings.pressed('walk_forward'))-Number(bindings.pressed('walk_back')):0;
        const steer=active?Number(bindings.pressed('steer_right'))-Number(bindings.pressed('steer_left')):0;
        const flags=active&&!placing?Number(bindings.pressed('sprint'))+2*Number(bindings.pressed('crouch'))+4*Number(bindings.pressed('secondary_action'))+32*Number(bindings.pressed('primary_action')):0;
        game.input(walk,steer,flags,action);
    }
    function act(action){
        if(starMap.isOpen()||(['primaryAction','dodge'].includes(action)&&!draw.isSurfaceView()))return;
        try{
            // 网页的一次跳跃点击提交一对按下与释放，地面和空中共用业务判断。
            if(action==='jump')input(28);
            input(codes[action]);
        }catch(e){warning=e.message;}
    }
    for(const button of hud.querySelectorAll('[data-action]'))button.onclick=()=>act(button.dataset.action);
    function changeEquipment(fn){
        try{fn();state=game.snapshot();requestSave();character.updateAttributes();character.updateInventory(state);}
        catch(e){warning='背包操作失败 · '+e.message;}
    }
    const character=bindCharacterPanel({art,game,usePill:()=>changeEquipment(()=>game.facilityAction(0,7)),equip:(id,slot)=>changeEquipment(()=>game.equipItem(id,slot)),unequip:(slot,bag,cell)=>changeEquipment(()=>game.unequipSlot(slot,bag,cell)),move:(id,bag,cell)=>changeEquipment(()=>game.moveItem(id,bag,cell)),rename:(bag,name)=>changeEquipment(()=>game.renameBag(bag,name))});
    character.updateAttributes();stats.hidden=false;hud.dataset.ready='true';
    function showStar(id){
        mouse?.release();clearInput();layout.close();starMap.open(id);
    }
    mouse=bindMouse(canvas,{
        rotate:draw.rotate,buttonDown:button=>{const key=mouseKeys[button];if(key)dispatchKey(key,key,false);},
        buttonUp:button=>bindings.up(mouseKeys[button]),
        selectPlanet:(x,y)=>{
            if(draw.isSurfaceView())return false;
            const id=draw.pickPlanet(x,y);if(id===null)return false;
            showStar(id);return true;
        },
        canCapture:()=>allowsWorldInput()&&!document.hidden,
        // 鼠标捕获只影响环视和鼠标动作，Esc 后保留正在按住的移动键。
        onModeChange:locked=>{if(!locked)bindings.clear(true);document.activeElement?.blur?.();},
        onStatus:text=>{hud.dataset.mouseStatus=text;}
    });
    function togglePanel(name){
        if(name!=='inventory'&&!draw.isSurfaceView())return;
        mouse.release();
        if(name!=='inventory')clearInput();
        if(starMap.isOpen())starMap.close();
        layout.toggle(name);
        if(layout.active()==='inventory')character.updateInventory(state);
    }
    function dispatchKey(key,source,repeat){
        const action=bindings.action(key);if(!action||settings.isOpen())return false;
        if(action==='settings'){if(!repeat)settings.open();return true;}
        const panel={inventory:'inventory',home:'home',shop:'shop'}[action];
        if(panel){if(!repeat)togglePanel(panel);return true;}
        if(action==='star_map'){if(!repeat){if(starMap.isOpen())starMap.close();else showStar();}return true;}
        if(action==='overview'||action==='surface_view'){
            if(!repeat){mouse.release();if(layout.active()!=='inventory')layout.close();if(starMap.isOpen())starMap.close();
                if(action==='overview')draw.overview();else draw.home();}
            return true;
        }
        if(layout.active()==='home'&&homePanel.isPreviewing()&&['walk_forward','walk_back','steer_left','steer_right'].includes(action)){
            if(!repeat)bindings.down(key,source);return true;
        }
        if(!allowsWorldInput())return false;
        if(action==='primary_action'&&!repeat&&!layout.isOpen()&&draw.isSurfaceView()&&game.constructionToolEquipped()){
            togglePanel('home');return true;
        }
        if(continuous.has(action)&&!repeat)bindings.down(key,source);
        // 网页保留单击攻击手感，两个物理键依据权威输入绑定提交对应通道。
        if(action==='primary_action'||action==='secondary_action'){
            const frame=state.combat_actors.get(state.player.id);
            const binding=action==='primary_action'?frame?.primary_binding:frame?.secondary_binding;
            if(!repeat&&binding?.kind===1&&draw.isSurfaceView()){input(action==='primary_action'?3:29);}
            return true;
        }
        if(actions[action]&&!repeat)act(actions[action]);
        return true;
    }
    window.addEventListener('keydown',e=>{
        if(tuning.open||settings.isOpen()||e.metaKey)return;
        if(e.code==='Escape'){
            if(e.defaultPrevented)return;
            if(starMap.isOpen()){e.preventDefault();starMap.close();}
            else if(layout.isOpen()){e.preventDefault();layout.close();}
            return;
        }
        if(e.target.matches?.('input,select,textarea,[contenteditable]'))return;
        if(dispatchKey(keyboardToken(e.code),e.code,e.repeat))e.preventDefault();
    });
    window.addEventListener('keyup',e=>bindings.up(e.code));
    window.addEventListener('blur',()=>bindings.clear());
    window.addEventListener('pagehide',store);
    let previous=performance.now(),previousRender=previous,lastUi=0;
    document.addEventListener('visibilitychange',()=>{
        previous=performance.now();clearInput();
        if(document.hidden)store();
    });
    // 背包与地表共用同一模拟，切换道具时持续提交移动输入。
    const timer=setInterval(()=>{
        if(document.hidden||tuning.open||starMap.isOpen()||settings.isOpen()){
            previous=performance.now();bindings.clear();walk=0;
            if(!document.hidden&&batchPending&&previous>=nextSave)store();
            return;
        }
        try{
            const now=performance.now(),elapsed=now-previous;previous=now;
            input();
            if(game.update(elapsed)>0)state=game.snapshot();
            if(now>=nextSave)store();
        }catch(e){clearInterval(timer);warning='模拟停止 · '+e.message;}
    },10);
    function refreshUi(){
        character.updateAttributes();
        if(layout.active()==='inventory')character.updateInventory(state);
        const shop=state.shop,estate=state.estate;
        if(layout.active()==='shop'){
            document.querySelector('#shop-info').textContent=(shop.shop_near?'可交易':'请靠近家园')+' · 金币 '+shop.gold+' · 浆果 '+shop.merchant_berries+' · 种子 '+shop.merchant_seeds;
            for(const [id,label,disabled] of [
                ['buyBerry','买浆果 '+shop.berry_buy_price,!shop.shop_near||!shop.merchant_berries||shop.gold<shop.berry_buy_price],
                ['sellBerry','卖浆果 +'+shop.berry_sell_price,!shop.shop_near||!state.berries||shop.merchant_gold<shop.berry_sell_price],
                ['buySeed','买种子 '+shop.seed_price,!shop.shop_near||!shop.merchant_seeds||shop.gold<shop.seed_price],
                ['buyTool','买钢制工具 '+shop.tool_price,!shop.shop_near||shop.tool_owned||!shop.merchant_tool_stock||shop.gold<shop.tool_price]
            ]){const button=document.getElementById(id);button.textContent=label;button.disabled=!!disabled;}
        }
        if(layout.active()!=='home'&&homePanel.isPreviewing()){homePanel.stopPreview();bindings.clear();}
        if(layout.active()==='home'){
            homePanel.refresh(state);
            document.querySelector('#home-info').textContent='木材 '+estate.wood+' · 石料 '+estate.stone+' · 长椅 '+estate.benches+' · 小屋 '+estate.cabins+' · 已摆放 '+estate.building_count;
            const discoveries=['浆果','木材','石料','绒耳兔','壳角兽','水系','山脉'],mask=state.planet.collection_mask;
            document.querySelector('#collection-summary').textContent='探索图鉴 '+discoveries.filter((_,i)=>mask&(1<<i)).length+'/7';
            document.querySelector('#collection-info').textContent=discoveries.map((name,i)=>(mask&(1<<i))?name:'未发现').join(' · ');
            const owns=state.universe.home_planet_id===state.universe.current_planet_id;
            for(const [id,label,disabled] of [
                ['craftBench','长椅：木 '+estate.bench_wood,!shop.shop_near||estate.wood<estate.bench_wood],
                ['craftCabin','小屋：木 '+estate.cabin_wood+' 石 '+estate.cabin_stone,!shop.shop_near||estate.wood<estate.cabin_wood||estate.stone<estate.cabin_stone],
                ['placeBench','摆放长椅',!estate.benches||!owns],['placeCabin','摆放小屋',!estate.cabins||!owns],
                ['removeBuilding','收回附近建筑',!estate.building_count||!owns]
            ]){const button=document.getElementById(id);button.textContent=label;button.disabled=!!disabled;}
        }
        // 常规事件只保留无障碍状态，不在游戏画面上持续显示说明。
        const text=warning||state.message;if(message.textContent!==text)message.textContent=text;
        const notice=document.querySelector('#error-notice');notice.hidden=!warning;if(warning)notice.textContent=warning;
    }
    function frame(now){
        const dt=Math.min((now-previousRender)/1000,.06);previousRender=now;
        const visual=draw(state,dt,now/1000,walk);
        Object.assign(hud.dataset,{distance:visual.distance.toFixed(3),total:visual.total,visible:visual.visible,
            points:visual.points,spheres:visual.spheres,surface:visual.surface.toFixed(3),space:visual.space.toFixed(3),
            style:state.planet.style,owned:String(state.universe.home_planet_id===state.universe.current_planet_id)});
        // 属性和背包最多约 6.7Hz 刷新；背包关闭时不请求物品快照。
        if(now-lastUi>=150){refreshUi();lastUi=now;}
        requestAnimationFrame(frame);
    }
    requestAnimationFrame(frame);
}
start().catch(e=>{const notice=document.querySelector('#error-notice');notice.hidden=false;notice.textContent='着陆失败 · '+e.message;});
