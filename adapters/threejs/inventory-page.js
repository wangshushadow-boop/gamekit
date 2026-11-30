// 页面只读取快照和提交指令，容量、堆叠与重量由 C++ 校验。
const $=id=>document.getElementById(id);
const labels={bread:'面包',iron_sword:'铁剑'};
const errors={1:'参数无效',2:'未知物品',4:'背包不存在',5:'物品不存在',6:'数量不足',7:'槽位不足',8:'超过重量上限',9:'物品类型不同',11:'背包非空'};
let wasm,client,bags=[],states=[],selected=null;
function status(text,error=false){$('status').textContent=text;$('status').classList.toggle('error',error);}
function quantity(){const n=Number($('quantity').value);if(!Number.isInteger(n)||n<1||n>1000)throw new Error('数量必须为 1–1000 的整数');return n;}
function render(){
    states=bags.map(id=>client.snapshot(id));
    if(selected&&!states[selected.bag].items.some(i=>i.id===selected.id))selected=null;
    for(let b=0;b<2;b++){
        const key=b?'b':'a',s=states[b],root=$('slots-'+key);
        $('info-'+key).textContent=s.used_slots+'/'+s.max_slots+' 槽 · '+s.weight_g+'/'+s.max_weight_g+' g';
        root.replaceChildren();
        for(let i=0;i<s.max_slots;i++){
            const item=s.items[i],el=document.createElement(item?'button':'div');
            el.className=item?'slot':'empty';
            if(item){
                el.textContent=(labels[item.definition_id]||item.definition_id)+' × '+item.quantity+' / '+item.max_stack+' · ID '+item.id;
                el.dataset.itemId=item.id.toString();
                if(selected&&selected.bag===b&&selected.id===item.id)el.classList.add('active');
                el.onclick=()=>{selected={bag:b,id:item.id};render();};
            }else el.textContent='空槽';
            root.append(el);
        }
    }
    $('actions').disabled=!selected;
    $('selection').textContent=selected?'背包 '+(selected.bag?'B':'A')+' · ID '+selected.id:'选择一个物品';
    $('target').replaceChildren();
    if(selected){
        for(const item of states[selected.bag].items){
            if(item.id===selected.id)continue;
            const opt=document.createElement('option');opt.value=item.id.toString();opt.textContent=(labels[item.definition_id]||item.definition_id)+' #'+item.id;$('target').append(opt);
        }
    }
    $('merge').disabled=!selected||!$('target').options.length;
}
function execute(fn){try{const code=fn();render();status(code===0?'操作成功':(errors[code]||'错误码 '+code),code!==0);}catch(e){status(e.message,true);}}
function reset(){
    const next=new InventoryClient(wasm);
    try{next.load('/templates/example.yaml');next.load('/templates/bread.yaml');const ids=[next.create(6,10000),next.create(6,10000)];if(client)client.dispose();client=next;bags=ids;selected=null;render();status('背包已就绪');}catch(e){next.dispose();throw e;}
}
(async()=>{
    wasm=await createInventoryModule();reset();
    $('controls').disabled=false;
    $('reset').onclick=()=>{try{reset();}catch(e){status(e.message,true);}};
    $('add-a').onclick=()=>execute(()=>client.add(bags[0],$('definition').value,quantity()));
    $('add-b').onclick=()=>execute(()=>client.add(bags[1],$('definition').value,quantity()));
    $('remove').onclick=()=>execute(()=>client.remove(bags[selected.bag],selected.id,quantity()));
    $('split').onclick=()=>execute(()=>client.split(bags[selected.bag],selected.id,quantity()));
    $('transfer').onclick=()=>execute(()=>client.transfer(bags[selected.bag],bags[1-selected.bag],selected.id,quantity()));
    $('merge').onclick=()=>execute(()=>client.merge(bags[selected.bag],selected.id,BigInt($('target').value)));
})().catch(e=>status(e.message,true));
