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
const format=n=>Number.isInteger(n)?String(n):n.toFixed(1);
function element(tag,cls){const e=document.createElement(tag);if(cls)e.className=cls;return e;}
function metric(target,key,symbol,label){
    const el=element('div','metric');el.title=label;el.append(icon(symbol));
    const value=element('output');value.dataset.stat=key;value.setAttribute('aria-label',label);el.append(value);target.append(el);return value;
}
export function bindCharacterPanel({art,game,equip,unequip,move,rename,usePill}){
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
    const tabRoot=document.querySelector('#bag-tabs'),grid=document.querySelector('#item-grid'),capacity=document.querySelector('#capacity');
    let active=0,pack=null,signature='',drag=null;
    const pillButton=document.querySelector('#inventory-use-pill');
    pillButton.onclick=usePill;
    const AUTO_CELL=0xffffffff;
    // 拖放只发送真实实例及目标包/格，业务层验证归属、容量和槽位。
    function clearDrag(){
        drag=null;
        for(const e of [...slotElements,...tabRoot.children,...grid.children])e.classList.remove('drop-target','drop-hover');
    }
    const currentItem=()=>drag&&pack?.items.find(x=>String(x.id)===drag.id&&x.slot===drag.slot&&x.bag_index===drag.bag&&x.slot_index===drag.cell);
    function setSource(node,item){
        node.draggable=!!item;
        node.ondragstart=item?event=>{
            clearDrag();
            drag={id:String(item.id),slot:item.slot,bag:item.bag_index,cell:item.slot_index};
            event.dataTransfer.effectAllowed='move';
            event.dataTransfer.setData('text/plain',drag.id);
            if(item.slot<0&&item.target_slot>=0)slotElements[item.target_slot]?.classList.add('drop-target');
        }:null;
        node.ondragend=clearDrag;
    }
    function bindDrop(node,accept,drop){
        node.ondragover=event=>{
            if(!accept())return;
            event.preventDefault();event.dataTransfer.dropEffect='move';node.classList.add('drop-hover');
        };
        node.ondragleave=()=>node.classList.remove('drop-hover');
        node.ondrop=event=>{
            if(!accept())return;
            event.preventDefault();event.stopPropagation();
            const item=currentItem();clearDrag();drop(item);
        };
    }
    slotElements.forEach((node,slot)=>bindDrop(node,()=>{
        const item=currentItem();return !!item&&item.slot<0&&item.target_slot===slot;
    },item=>equip(item.id,slot)));
    function dropIntoBag(item,bag,cell){
        if(item.slot>=0)unequip(item.slot,bag,cell);
        else move(item.id,bag,cell);
    }
    window.addEventListener('dragend',clearDrag);
    function drawItems(){
        if(!pack)return;
        const rows=new Map(pack.items.filter(i=>i.slot<0&&i.bag_index===active).map(i=>[i.slot_index,i]));
        const scroll=grid.scrollTop;grid.replaceChildren();
        for(let i=0;i<pack.bag_slots;++i){
            const item=rows.get(i),cell=element('div','item-cell'+(item?'':' empty'));
            cell.dataset.cell=String(i);
            if(item){
                cell.dataset.itemId=String(item.id);cell.dataset.definitionId=item.definition_id;
                cell.title=item.name+' ×'+item.quantity;
                cell.setAttribute('aria-label',cell.title);cell.append(itemIcon(item));
                const count=element('span','item-count');count.textContent='×'+item.quantity;cell.append(count);
                setSource(cell,item);
                if(item.target_slot>=0)cell.ondblclick=()=>equip(item.id,item.target_slot);
            }else cell.setAttribute('aria-label','空格 '+(i+1));
            bindDrop(cell,()=>!!currentItem(),row=>dropIntoBag(row,active,i));
            grid.append(cell);
        }
        capacity.textContent=rows.size+' / '+pack.bag_slots;
        capacity.title='当前背包 '+rows.size+'/'+pack.bag_slots+' · 全部背包 '+pack.bag_used+'/'+(pack.bag_count*pack.bag_slots)+' · '+pack.bag_weight_g+'/'+pack.bag_max_weight_g+' g';
        grid.title=capacity.title;
        grid.scrollTop=scroll;
    }
    function selectBag(i){
        active=i;clearDrag();
        for(const b of tabRoot.querySelectorAll('[data-bag]'))b.setAttribute('aria-pressed',String(Number(b.dataset.bag)===active));
        grid.scrollTop=0;drawItems();
    }
    function drawTabs(){
        tabRoot.replaceChildren();
        pack.bag_names.forEach((name,i)=>{
            const button=element('button','bag-tab');button.type='button';button.dataset.bag=String(i);button.title=name+' · 拖入物品';
            button.setAttribute('aria-pressed',String(i===active));button.textContent=name;
            button.onclick=()=>selectBag(i);
            bindDrop(button,()=>!!currentItem(),item=>dropIntoBag(item,i,AUTO_CELL));
            tabRoot.append(button);
        });
        const edit=element('button','bag-rename');edit.type='button';edit.textContent='✎';edit.title='重命名当前背包';edit.setAttribute('aria-label',edit.title);
        edit.onclick=()=>{const name=prompt('背包名称',pack.bag_names[active]);if(name!==null&&name.trim())rename(active,name.trim());};
        tabRoot.append(edit);
    }
    function updateAttributes(){
        const a=game.attributes();
        for(const [key,,,read] of attributes)attrValues.get(key).textContent=read(a);
    }
    function updateInventory(state){
        const next=game.inventory(),recipe=game.homeProcess(5);
        pillButton.hidden=!next.items.some(item=>item.slot<0&&item.name===recipe.output);
        pillButton.disabled=state.player.hp>=state.player.max_health;
        pillButton.textContent='服用'+recipe.output+'（恢复 '+recipe.heal+' 生命）';
        resourceValues.get('gold').textContent=String(next.gold);
        resourceValues.get('bag-health').textContent=format(state.player.hp);
        for(const key of ['berries','seeds','friendship'])resourceValues.get(key).textContent=String(key==='seeds'?state.shop.seeds:state[key]);
        const nextSignature=JSON.stringify(next.bag_names)+'#'+next.bag_slots+'#'+next.items.map(i=>[i.id,i.slot,i.bag_index,i.slot_index,i.definition_id,i.quantity].join(':')).join('|');
        const namesChanged=!pack||JSON.stringify(pack.bag_names)!==JSON.stringify(next.bag_names);
        pack=next;
        if(active>=pack.bag_count)active=0;
        if(namesChanged)drawTabs();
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
        preview.update(state.equipment_visuals);
        drawItems();
    }
    return {updateAttributes,updateInventory};
}
