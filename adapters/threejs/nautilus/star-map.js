import {styles} from './planet-view.js';
const ownership=['无主','私人','废弃','公共'];
const colors=['#93b879','#8fc482','#73b8de','#d3ab71','#d5e7ef'];

// 星图只呈现 C++ 的目录，不在 JS 中分配坐标、所有权或旅行状态。
export function bindStarMap(game,commit,notify){
    const panel=document.querySelector('#universe-menu'),list=document.querySelector('#star-list'),map=document.querySelector('#star-map');
    const info=document.querySelector('#star-info'),filter=document.querySelector('#star-filter');
    const visit=document.querySelector('#star-visit'),claim=document.querySelector('#star-claim'),abandon=document.querySelector('#star-abandon');
    let selected=null,rows=[],state=null;
    function choose(id){selected=rows.find(p=>p.id===id)||null;draw();}
    function draw(){
        const filtered=rows.filter(p=>filter.value==='all'||String(p.status)===filter.value);
        list.replaceChildren();map.replaceChildren();
        const scale=Math.max(1,...rows.map(p=>Math.max(Math.abs(p.x),Math.abs(p.y))))*1.12;
        for(const p of filtered){
            const button=document.createElement('button');
            button.textContent=(p.id===state.home_planet_id?'家园 · ':'')+(p.id===state.current_planet_id?'当前位置 · ':'')+styles[p.style]+' · '+ownership[p.status]+' #'+p.id;
            button.className=p.id===selected?.id?'selected':'';button.dataset.planetId=String(p.id);
            button.onclick=()=>choose(p.id);list.append(button);
            const dot=document.createElementNS('http://www.w3.org/2000/svg','circle');
            dot.setAttribute('cx',String(200+p.x/scale*184));dot.setAttribute('cy',String(120-p.y/scale*104));
            dot.setAttribute('r',p.id===selected?.id?'7':p.id===state.home_planet_id?'6':'3.8');dot.setAttribute('fill',colors[p.style]);
            if(p.id===state.home_planet_id||p.id===selected?.id){dot.setAttribute('stroke','#fff4bf');dot.setAttribute('stroke-width','1.5');}
            dot.style.cursor='pointer';dot.onclick=()=>choose(p.id);map.append(dot);
        }
        const p=selected;
        if(!p){info.textContent='请选择星球';visit.disabled=claim.disabled=true;return;}
        const weather=game.weather(p.id),names=['晴朗','降雨','风沙','降雪','雾','风暴'];
        const from=rows.find(row=>row.id===state.current_planet_id);
        const distance=Math.hypot(p.x-from.x,p.y-from.y,p.z-from.z);
        info.textContent=styles[p.style]+' · '+ownership[p.status]+' · 坐标 ('+p.x+', '+p.y+', '+p.z+') · 距离 '+distance.toFixed(1)+' · '+names[weather.type]+' '+weather.temperature_c.toFixed(1)+'°C';
        visit.disabled=p.id===state.current_planet_id||(p.status===1&&p.owner_id!==state.player_id);
        claim.disabled=p.status!==0&&p.status!==2;claim.textContent=state.home_planet_id?'搬家到此星球':'认领星球';
        abandon.disabled=state.home_planet_id===0n;
    }
    function open(id){
        state=game.universe();rows=game.planets();selected=rows.find(p=>p.id===(id??state.current_planet_id));
        filter.value='all';panel.hidden=false;game.pause();draw();
    }
    function action(id,mode){
        if(!id)return;
        if(mode===1&&state.home_planet_id&&!confirm('搬家会放弃原家园，建筑和植物留在原星球。继续？'))return;
        if(mode===2&&!confirm('放弃当前家园？可继续旅行，建筑和植物留在原星球。'))return;
        try{commit(id,mode);}catch(e){notify(e.message);state=game.universe();rows=game.planets();draw();}
    }
    filter.onchange=draw;
    visit.onclick=()=>action(selected?.id,0);claim.onclick=()=>action(selected?.id,1);abandon.onclick=()=>action(state.home_planet_id,2);
    document.querySelector('#star-close').onclick=()=>{panel.hidden=true;game.pause();};
    document.querySelector('#new-planet').onclick=()=>open();
    return {isOpen:()=>!panel.hidden,open};
}
