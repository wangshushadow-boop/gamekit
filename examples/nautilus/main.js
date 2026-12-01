import {Island} from './island.js';
import {createView} from './view.js';
import {restore,save} from './save.js';
import {GameKit} from './gamekit.js';
import {SimulationClock} from './clock.js';

async function start(){
    const response=await fetch('./world.json',{cache:'no-cache'});
    if(!response.ok)throw new Error('星球配置加载失败');
    const combat=new CombatClient(await createCombatModule());
    const config=await response.json();
    const kit=new GameKit(await createEquipmentModule(),config);
    const game=new Island(config,combat,combat.load('/combat/example.yaml','melee_basic'),kit);
    let writable=true;
    try{restore(game);}catch{writable=false;game.message='存档读取失败，本次游玩不会覆盖原存档。';}
    const canvas=document.querySelector('canvas');
    const draw=createView(canvas,game);
    const stats=document.querySelector('#stats'),message=document.querySelector('#message');
    function store(){
        if(writable)try{save(game);}catch{writable=false;game.message='浏览器未能保存本次进度。';}
    }
    const held=new Set();
    const heldKeys=new Set(['w','a','s','d','shift','control','g']);
    const actions={e:'interact',r:'plant',' ':'jump'};
    const pending=[];
    function act(action){pending.push(action);}
    for(const action of [...Object.values(actions),'attack'])document.getElementById(action).onclick=()=>act(action);
    canvas.addEventListener('mousedown',e=>{
        if(e.button===0 && !held.has('g'))act('attack');
        e.preventDefault();
    });
    window.addEventListener('keydown',e=>{
        const key=e.key.toLowerCase();
        if(e.metaKey || e.altKey)return;
        if(heldKeys.has(key)){e.preventDefault();held.add(key);}
        if(actions[key]){
            e.preventDefault();
            if(!e.repeat)act(actions[key]);
        }
    });
    window.addEventListener('keyup',e=>held.delete(e.key.toLowerCase()));
    window.addEventListener('blur',()=>held.clear());
    for(const button of document.querySelectorAll('[data-key]')){
        button.onpointerdown=e=>{button.setPointerCapture(e.pointerId);held.add(button.dataset.key);};
        button.onlostpointercapture=()=>held.delete(button.dataset.key);
    }
    window.addEventListener('pagehide',store);
    const clock=new SimulationClock(20,10);
    clock.reset(performance.now());
    document.addEventListener('visibilitychange',()=>{
        clock.reset(performance.now());
        if(document.hidden){held.clear();pending.length=0;store();}
    });
    let lastSave=performance.now(),previousRender=lastSave,walk=0;
    // 业务定时器推进 50Hz 模拟，RAF 只读取状态渲染。单线程，不引入 Worker。
    setInterval(()=>{
        if(document.hidden)return;
        const now=performance.now();
        clock.advance(now,dt=>{
            const actions=pending.splice(0);
            for(const action of actions)game[action]();
            walk=Number(held.has('w'))-Number(held.has('s'));
            game.tick(dt,walk,Number(held.has('d'))-Number(held.has('a')),{
                sprint:held.has('shift'),crouch:held.has('control'),guard:held.has('g')
            });
            if(actions.length)store();
        });
        if(now-lastSave>3000){store();lastSave=now;}
    },10);
    function frame(now){
        const dt=Math.min((now-previousRender)/1000,.06);previousRender=now;
        draw(dt,now/1000,walk);
        stats.textContent='生命 '+game.playerHealth+'　浆果 '+game.berries+'　亲密 '+game.friendship;
        message.textContent=game.message;
        requestAnimationFrame(frame);
    }
    requestAnimationFrame(frame);
}
start().catch(e=>{document.querySelector('#message').textContent='着陆失败 · '+e.message;});
