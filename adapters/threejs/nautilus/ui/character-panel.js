import {icon,itemIcon} from './icons.js';
import {createCharacterPreview} from './character-preview.js';

const attributes=[
    // 固定与参考图一致的三行两列顺序。等级未实现，不伪造等级数值。
    ['level','star','等级（尚未启用）',()=> '—'],
    ['health','health','生命',a=>format(a.health)+'/'+format(a.max_health)],
    ['attack','attack','攻击',a=>format(a.attack)],
    ['defense','defense','防御',a=>format(a.defense)],
    ['speed','speed','移速（米/秒）',a=>format(a.movement_speed_mps)],
    ['stamina','stamina','体力',a=>format(a.stamina)+'/'+format(a.max_stamina)]
];
const slots=[
    ['main_hand','slot_main_hand','主手'],['off_hand','slot_off_hand','副手'],['head','slot_head','头部'],
    ['chest','slot_chest','身体'],['legs','slot_legs','腿部'],['feet','slot_feet','脚部'],['ring','slot_ring','饰品']
];
const filters=[
    ['all','grid','全部',()=>true],
    ['armor','chest','防具',i=>i.category==='armor'],
    ['resource','resource','材料及种子',i=>i.category==='resource'||i.category==='seed'],
    ['food','food','食物',i=>i.category==='food'],
    ['weapon','tool_filter','武器及工具',i=>i.category==='weapon'],
    ['other','more','其他',i=>!['weapon','armor','resource','food','seed'].includes(i.category)]
];
const format=n=>Number.isInteger(n)?String(n):n.toFixed(1);
function element(tag,cls){const e=document.createElement(tag);if(cls)e.className=cls;return e;}
function metric(target,key,symbol,label){
    const el=element('div','metric');el.title=label;el.append(icon(symbol));
    const value=element('output');value.dataset.stat=key;value.setAttribute('aria-label',label);el.append(value);target.append(el);return value;
}
export function bindCharacterPanel({art,game,equip,unequip}){
    const stats=document.querySelector('#attribute-values'),resources=document.querySelector('#resource-values');
    const attrValues=new Map(attributes.map(([key,symbol,label])=>[key,metric(stats,key,symbol,label)]));
    attrValues.get('level').parentElement.dataset.pending='true';
    const resourceValues=new Map([['bag-health','health','生命'],['berries','berry','浆果'],['friendship','friendship','亲密度'],['gold','coin','金币'],['seeds','seed','种子']].map(([key,symbol,label])=>[key,metric(resources,key,symbol,label)]));
    const figure=document.querySelector('#equipment-preview'),portrait=document.querySelector('#portrait');
    const preview=createCharacterPreview(art,portrait,figure);
    const slotsRoot=document.querySelector('#equipment-slots');
    const slotElements=slots.map(([key,symbol,label],i)=>{
        const e=element('div','equipment-slot');e.dataset.slot=String(i);e.dataset.position=key;e.title=label;
        e.setAttribute('aria-label',label+'：空');e.append(icon(symbol));slotsRoot.append(e);return e;
    });
    const filterRoot=document.querySelector('#item-filters'),grid=document.querySelector('#item-grid'),capacity=document.querySelector('#capacity');
    let active='all',pack=null,signature='',drag=null;
    // 只携带实例 ID，释放时重新校验最新权威快照，禁止错槽或过期物品。
    function clearDrag(){
        drag=null;
        for(const e of slotElements)e.classList.remove('drop-target','drop-hover');
        grid.classList.remove('drop-target','drop-hover');
    }
    const currentItem=()=>drag&&pack?.items.find(x=>String(x.id)===drag.id&&x.slot===drag.slot);
    function beginDrag(event,item){
        clearDrag();
        drag={id:String(item.id),slot:item.slot};
        event.dataTransfer.effectAllowed='move';
        event.dataTransfer.setData('text/plain',drag.id);
        if(item.slot===-2&&item.target_slot>=0)slotElements[item.target_slot]?.classList.add('drop-target');
        if(item.slot>=0)grid.classList.add('drop-target');
    }
    function setSource(node,item){
        node.draggable=!!item;
        node.ondragstart=item?event=>beginDrag(event,item):null;
        node.ondragend=clearDrag;
    }
    function canWear(slot){
        const item=currentItem();
        return item&&item.slot===-2&&item.target_slot===slot;
    }
    slotElements.forEach((node,slot)=>{
        node.ondragover=event=>{
            if(!canWear(slot))return;
            event.preventDefault();event.dataTransfer.dropEffect='move';node.classList.add('drop-hover');
        };
        node.ondragleave=()=>node.classList.remove('drop-hover');
        node.ondrop=event=>{
            if(!canWear(slot))return;
            event.preventDefault();const id=currentItem().id;clearDrag();equip(id,slot);
        };
    });
    grid.ondragover=event=>{
        if(!(currentItem()?.slot>=0))return;
        event.preventDefault();event.dataTransfer.dropEffect='move';grid.classList.add('drop-hover');
    };
    grid.ondragleave=event=>{if(!grid.contains(event.relatedTarget))grid.classList.remove('drop-hover');};
    grid.ondrop=event=>{
        const item=currentItem();if(!item||item.slot<0)return;
        event.preventDefault();const slot=item.slot;clearDrag();unequip(slot);
    };
    window.addEventListener('dragend',clearDrag);
    function drawItems(){
        if(!pack)return;
        const items=pack.items.filter(i=>i.slot<0),filter=filters.find(f=>f[0]===active)[3];
        const rows=items.filter(filter);
        const scroll=grid.scrollTop;
        grid.replaceChildren();
        for(const item of rows){
            const canEquip=item.slot===-2&&item.target_slot>=0;
            const cell=element('div','item-cell');cell.dataset.itemId=String(item.id);cell.dataset.definitionId=item.definition_id;
            cell.title=item.name+(canEquip?' · 拖到装备槽':'')+' ×'+item.quantity;
            cell.setAttribute('aria-label',cell.title);cell.append(itemIcon(item));
            const count=element('span','item-count');count.textContent='×'+item.quantity;cell.append(count);
            if(canEquip)setSource(cell,item);
            grid.append(cell);
        }
        const total=active==='all'?pack.bag_slots+pack.tool_slots:Math.max(10,Math.ceil(rows.length/5)*5);
        for(let i=rows.length;i<total;++i){const cell=element('div','item-cell empty');cell.setAttribute('aria-hidden','true');grid.append(cell);}
        grid.scrollTop=scroll;
    }
    for(const [id,symbol,label] of filters){
        const button=element('button','filter-button');button.type='button';button.dataset.filter=id;button.title=label;
        button.setAttribute('aria-label',label);button.setAttribute('aria-pressed',String(id===active));button.append(icon(symbol));
        button.onclick=()=>{active=id;for(const b of filterRoot.children)b.setAttribute('aria-pressed',String(b.dataset.filter===id));grid.scrollTop=0;drawItems();};
        filterRoot.append(button);
    }
    function updateAttributes(){
        const a=game.attributes();
        for(const [key,,,read] of attributes)attrValues.get(key).textContent=read(a);
    }
    function updateInventory(state){
        const next=game.inventory();
        resourceValues.get('gold').textContent=String(next.gold);
        resourceValues.get('bag-health').textContent=format(state.player.hp);
        for(const key of ['berries','seeds','friendship'])resourceValues.get(key).textContent=String(key==='seeds'?state.shop.seeds:state[key]);
        const nextSignature=next.items.map(i=>i.id+':'+i.slot+':'+i.definition_id+':'+i.quantity).join('|')+'#'+next.bag_slots+':'+next.tool_slots;
        pack=next;
        capacity.textContent=(next.bag_used+next.tool_used)+' / '+(next.bag_slots+next.tool_slots);
        capacity.title='背包 '+next.bag_used+'/'+next.bag_slots+' · 工具袋 '+next.tool_used+'/'+next.tool_slots+' · '+next.bag_weight_g+'/'+next.bag_max_weight_g+' g';
        grid.title=capacity.title;
        if(signature===nextSignature)return;
        clearDrag();signature=nextSignature;
        slots.forEach(([key,symbol,label],i)=>{
            const item=next.items.find(row=>row.slot===i),e=slotElements[i];
            e.classList.toggle('equipped',!!item);
            // 空槽轮廓仅说明用途，不是实际物品，不可拖动。
            e.replaceChildren(item?itemIcon(item):icon(symbol));
            setSource(e,item);e.title=label+'：'+(item?item.name+' · 拖回背包卸下':'空');
            e.setAttribute('aria-label',e.title);
            e.dataset.definitionId=item?.definition_id||'';
        });
        preview.update(state.equipment_mask);
        drawItems();
    }
    return {updateAttributes,updateInventory};
}
