// 设施与物品都用 C++ 实例 ID；客户端只选择目标和显示状态。
export function bindHomePanel(game,draw,refreshState){
    const byId=id=>document.getElementById(id);
    const kinds=byId('building-kind'),facilities=byId('facility-id');
    const direction=byId('transfer-direction'),items=byId('transfer-item'),quantity=byId('transfer-quantity');
    const feedback=byId('estate-feedback');
    let previewing=false,rotation=0,state=null;
    function options(select,entries){
        const signature=JSON.stringify(entries);
        if(select.dataset.options===signature)return;
        const previous=select.value;
        select.replaceChildren(...entries.map(([value,text])=>new Option(text,value)));
        if(entries.some(([value])=>String(value)===previous))select.value=previous;
        select.dataset.options=signature;
    }
    function stopPreview(){
        previewing=false;rotation=0;draw.setPlacementPreview(null);
        byId('placement').hidden=true;
    }
    function updatePreview(){
        try{
            const preview=game.previewBuilding(Number(kinds.value),rotation);
            draw.setPlacementPreview(preview);
            byId('place-kit').disabled=!preview.allowed;
            byId('placement-help').textContent=preview.allowed?'位置可用。移动或转向可调整位置。':'这里不能摆放。请移动或转向选择空地。';
        }catch(e){stopPreview();feedback.textContent=e.message;}
    }
    function command(run,success){
        try{
            run();state=refreshState();feedback.textContent=success;refresh(state);
        }catch(e){feedback.textContent=e.message;}
    }
    function updateFacilities(estate,catalog,owns){
        const buildings=estate.buildings.filter(b=>b.kind>=3);
        // 仅决定列表顺序，交互距离、权限均由核心检查。
        const distance=b=>Math.acos(Math.min(1,Math.max(-1,b.p.reduce((sum,x,i)=>sum+x*state.player.p[i],0))))*state.radius;
        buildings.sort((a,b)=>distance(a)-distance(b));
        options(facilities,buildings.map(b=>[b.id,catalog.get(b.kind).name+' #'+b.id]));
        const selected=buildings.find(b=>b.id===facilities.value);
        facilities.disabled=!selected;
        let facility=null,status='请先建造仓库、灵田或丹炉。';
        if(selected){
            try{
                facility=game.facility(selected.id);
                if(facility.kind===3)status='仓库格位 '+facility.item_count+' / '+facility.capacity;
                else if(!facility.phase)status=facility.kind===4?'灵田空闲，可播种。':'丹炉空闲，可投料。';
                else if(facility.phase===2)status=facility.kind===4?'灵草已成熟。':'丹药已炼成。';
                else status=(facility.kind===4?'生长中':'炼制中')+' · 剩余 '+Math.ceil(facility.remaining_ms/1000)+' 秒';
            }catch(e){status=e.message;facility=null;}
        }
        if(facility?.kind===4||facility?.kind===5){
            const recipe=game.homeProcess(facility.kind);
            status+=' '+recipe.input+' ×'+recipe.inputCount+' → '+recipe.output+' ×'+recipe.outputCount+' · '+recipe.duration+' 秒';
        }
        byId('facility-status').textContent=status;
        byId('warehouse-controls').hidden=facility?.kind!==3||!owns;
        if(facility?.kind===3&&owns){
            const depositing=direction.value==='1';
            try{
                const rows=depositing?game.inventory().items.filter(row=>row.slot<0):game.warehouseItems(selected.id);
                options(items,rows.map(row=>[String(row.id),row.name+' ×'+row.quantity]));
                const item=rows.find(row=>String(row.id)===items.value);
                quantity.max=String(item?.quantity||1);
                byId('transfer-confirm').disabled=!item||!quantity.validity.valid||!Number.isInteger(quantity.valueAsNumber);
            }catch(e){options(items,[]);byId('transfer-confirm').disabled=true;byId('facility-status').textContent=e.message;}
        }
        for(const [id,kind,phase] of [['sow',4,0],['harvest',4,2],['brew',5,0],['claim-pill',5,2]]){
            byId(id).hidden=facility?.kind!==kind||facility.phase!==phase||!owns;
        }
        byId('remove-facility').hidden=!facility||!owns;
    }
    function refresh(next){
        state=next;
        const catalog=new Map([3,4,5].map(kind=>[kind,game.buildOption(kind)]));
        options(kinds,[...catalog.values()].map(row=>[row.kind,row.name]));
        const option=catalog.get(Number(kinds.value)),estate=state.estate;
        const owns=state.universe.home_planet_id===state.universe.current_planet_id;
        let cost='木材 '+option.wood+' · 石料 '+option.stone+' · 已有套件 '+option.owned;
        if(!owns)cost+=' · 仅能在自己的星球建造';
        else if(!state.shop.shop_near)cost+=' · 靠近家园工作台可制作套件';
        byId('building-cost').textContent=cost;
        byId('craft-kit').disabled=!owns||!state.shop.shop_near||estate.wood<option.wood||estate.stone<option.stone;
        byId('start-preview').disabled=!owns||!option.owned||previewing;
        if(previewing)updatePreview();
        updateFacilities(estate,catalog,owns);
    }
    kinds.onchange=()=>{stopPreview();refresh(state);};
    facilities.onchange=direction.onchange=items.onchange=quantity.oninput=()=>refresh(state);
    byId('start-preview').onclick=()=>{previewing=true;byId('placement').hidden=false;refresh(state);};
    byId('rotate-ghost').onclick=()=>{rotation=(rotation+Math.PI/4)%(2*Math.PI);updatePreview();};
    byId('cancel-preview').onclick=()=>{stopPreview();refresh(state);};
    byId('craft-kit').onclick=()=>command(()=>game.craftBuilding(Number(kinds.value)),'套件已放入背包。');
    byId('place-kit').onclick=()=>command(()=>{
        game.placeBuilding(Number(kinds.value),rotation);stopPreview();
    },'设施已建成。');
    byId('remove-facility').onclick=()=>command(()=>game.removeBuilding(facilities.value),'设施已收回。');
    byId('transfer-confirm').onclick=()=>command(()=>game.facilityAction(facilities.value,Number(direction.value),items.value,quantity.valueAsNumber),'物品已转移。');
    for(const [id,operation,message] of [['sow',3,'种子已播下。'],['harvest',4,'灵草已收获。'],['brew',5,'丹炉已开工。'],['claim-pill',6,'丹药已领取。']]){
        byId(id).onclick=()=>command(()=>game.facilityAction(facilities.value,operation),message);
    }
    byId('use-pill').onclick=()=>command(()=>game.facilityAction(0,7),'已服用回血丹。');
    return {refresh,stopPreview,isPreviewing:()=>previewing};
}
