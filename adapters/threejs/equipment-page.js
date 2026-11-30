// 槽位、物品和属性来自统一 C API 的真实快照。
const $=id=>document.getElementById(id);
const labels={iron_sword:'铁剑',steel_sword:'钢剑',iron_helmet:'铁盔',bread:'面包'};
const slotNames=['主手','副手','头部','胸部','腿部','脚部','戒指'];
const errors={1:'参数无效',2:'角色无效或已死亡',6:'没有对应装备规则',8:'物品不在背包中',9:'装备槽不兼容',10:'装备槽已占用，请使用换装',11:'装备槽为空',12:'背包槽位不足',13:'超过重量上限',14:'属性修正失败'};
let client,selected=0n,state;const names=new Map();
function status(message,error=false){$('status').textContent=message;$('status').classList.toggle('error',error);}
function render(){
    state=client.snapshot();
    $('attack').textContent=state.character.attack;$('defense').textContent=state.character.defense;
    $('base-attack').textContent='基础 '+state.character.base_attack;$('base-defense').textContent='基础 '+state.character.base_defense;
    $('bag-info').textContent=state.bag.used_slots+'/'+state.bag.max_slots+' 槽 · '+state.bag.weight_g+'/'+state.bag.max_weight_g+' g';
    for(const i of state.bag.items)names.set(i.id,labels[i.definition_id]||i.definition_id);
    if(!state.bag.items.some(i=>i.id===selected))selected=state.bag.items[0]?.id||0n;
    $('slots').replaceChildren();
    state.slots.forEach((id,index)=>{
        const row=document.createElement('div');row.className='row';row.dataset.slot=index;
        const a=document.createElement('span'),b=document.createElement('strong');
        a.textContent=slotNames[index];b.textContent=id?(names.get(id)||'装备')+' #'+id:'空';
        row.append(a,b);$('slots').append(row);
    });
    $('items').replaceChildren();
    for(const i of state.bag.items){
        const button=document.createElement('button');button.className='item'+(i.id===selected?' active':'');
        button.dataset.definition=i.definition_id;button.dataset.itemId=i.id.toString();
        button.textContent=(labels[i.definition_id]||i.definition_id)+' × '+i.quantity+' · ID '+i.id;
        button.onclick=()=>{selected=i.id;render();};$('items').append(button);
    }
    $('equip').disabled=$('swap').disabled=$('remove').disabled=!selected;
}
function execute(fn,kind='equipment'){
    try{const code=fn();render();status(code===0?'操作成功':(kind==='equipment'?errors[code]:'背包操作失败，错误码 '+code)||'错误码 '+code,code!==0);}
    catch(e){status(e.message,true);}
}
(async()=>{
    client=new EquipmentClient(await createEquipmentModule());client.init();render();
    $('controls').disabled=$('actions').disabled=false;
    $('add').onclick=()=>execute(()=>client.add($('definition').value),'inventory');
    $('remove').onclick=()=>execute(()=>client.remove(selected),'inventory');
    $('equip').onclick=()=>execute(()=>client.equip(Number($('slot').value),selected));
    $('swap').onclick=()=>execute(()=>client.swap(Number($('slot').value),selected));
    $('unequip').onclick=()=>execute(()=>client.unequip(Number($('slot').value)));
    $('reset').onclick=()=>location.reload();status('装备场景已就绪');
})().catch(e=>status(e.message,true));
