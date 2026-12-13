import {assign,keyboardToken,mouseKeys,parse,validate} from './bindings.mjs';
// 通用配置对话框：编辑副本，确认保存前不修改有效键位。
export function bindSettings(bindings,onOpen,onClose){
    const dialog=document.createElement('dialog');dialog.id='input-settings';
    dialog.style.cssText='width:min(520px,90vw);max-height:85vh;overflow:auto;background:#fff5e5;color:#294036;border:1px solid #e3d5ba;border-radius:16px;padding:18px';
    const title=document.createElement('h2');title.textContent='按键设置';dialog.append(title);
    const status=document.createElement('p');status.setAttribute('role','status');dialog.append(status);
    const rows=document.createElement('div');dialog.append(rows);
    let draft={},capture=null,ignoreClick=false;
    const button=(parent,label,fn)=>{const b=document.createElement('button');b.type='button';b.textContent=label;b.onclick=fn;parent.append(b);return b;};
    function render(){
        rows.replaceChildren();
        for(const action of Object.keys(bindings.defaults)){
            const row=document.createElement('div');row.style.cssText='display:grid;grid-template-columns:1fr 1fr 1fr auto;gap:6px;margin:5px 0;align-items:center';
            const label=document.createElement('span');label.textContent=bindings.labels[action];row.append(label);
            for(let i=0;i<2;i++){
                const cell=document.createElement('span');cell.style.display='flex';row.append(cell);
                const b=button(cell,draft[action][i]||'—',()=>{capture={action,i};status.textContent='请按新键，Esc 取消捕获';b.textContent='请按键…';});b.dataset.action=action;b.dataset.slot=i;
                button(cell,'×',()=>{capture=null;draft[action].splice(i,1);render();}).setAttribute('aria-label','清除'+bindings.labels[action]);
            }
            button(row,'重置',()=>{capture=null;let next=structuredClone(draft);next[action]=[];
                for(const key of bindings.defaults[action]){const candidate=assign(next,action,next[action].length,key,false);if(!candidate){status.textContent='默认键已被其他动作占用，请先解除冲突';return;}next=candidate;}draft=next;render();});
            rows.append(row);
        }
    }
    const transfer=document.createElement('textarea');transfer.placeholder='复制或粘贴跨客户端 YAML 配置';transfer.rows=3;transfer.style.width='100%';dialog.append(transfer);
    button(dialog,'导出文本',()=>{transfer.value=JSON.stringify(draft,null,2);transfer.select();});
    button(dialog,'导入文本',()=>{try{draft=validate(parse(transfer.value),bindings.defaults);capture=null;render();status.textContent='已导入，保存后生效';}catch(e){status.textContent=e.message;}});
    button(dialog,'恢复默认',()=>{draft=structuredClone(bindings.defaults);capture=null;render();});
    button(dialog,'取消',()=>dialog.close());
    button(dialog,'保存应用',()=>{try{bindings.save(draft);dialog.close();}catch(e){status.textContent='保存失败：'+e.message;}});
    dialog.addEventListener('close',()=>{capture=null;onClose();});
    dialog.addEventListener('cancel',e=>{if(capture){e.preventDefault();capture=null;render();status.textContent='已取消绑定';}});
    document.body.append(dialog);
    function accept(key){
        if(!capture)return;
        const {action,i}=capture;
        try{
            let next=assign(draft,action,i,key);
            if(!next&&confirm(key+' 已绑定其他动作，是否替换？'))next=assign(draft,action,i,key,true);
            if(next)draft=next;
            status.textContent=next?'绑定已修改':'已取消替换';
        }catch(e){status.textContent=e.message;}
        capture=null;render();
    }
    window.addEventListener('keydown',e=>{
        if(!dialog.open)return;
        if(capture){e.preventDefault();e.stopImmediatePropagation();if(e.repeat)return;
            if(e.code==='Escape'){capture=null;render();status.textContent='已取消绑定';}
            else accept(keyboardToken(e.code));}
    },true);
    window.addEventListener('mousedown',e=>{if(dialog.open&&capture){e.preventDefault();e.stopImmediatePropagation();ignoreClick=e.button===0;accept(mouseKeys[e.button]);}},true);
    window.addEventListener('click',e=>{if(ignoreClick){ignoreClick=false;e.preventDefault();e.stopImmediatePropagation();}},true);
    dialog.addEventListener('contextmenu',e=>e.preventDefault());
    function replaceBindings(next){
        const editing=dialog.open&&JSON.stringify(draft)!==JSON.stringify(bindings.current);
        bindings=next;
        if(!dialog.open)return;
        if(!editing)draft=structuredClone(bindings.current);
        capture=null;render();
        status.textContent=editing?'默认键位已更新，保留当前草稿':'默认键位已更新';
    }
    return {replaceBindings,isOpen:()=>dialog.open,open(){if(dialog.open)return;onOpen();draft=structuredClone(bindings.current);capture=null;status.textContent=bindings.loadWarning||'';transfer.value='';render();dialog.showModal();}};
}
