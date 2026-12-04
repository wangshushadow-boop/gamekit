import {parse,validate} from '../common/input/bindings.mjs';
import {parseCameraConfig} from './planet-lod.mjs';
import {applyGearVisuals} from './character-visual.js';

const defaultsKey='nautilus.new-home-config';
const header='# nautilus-config ';
const created=path=>path==='world.yaml'||path==='templates/universe.yaml'||path==='templates/home/catalog.yaml'||path==='templates/combat/actors.yaml'||path.startsWith('templates/planet/');

// MEMFS 中的原始包保持可读。两个暂存目录轮换，失败的编辑不会覆盖当前实例使用的文件。
export function configFiles(fs){
    const originals=new Map();
    function scan(dir){
        for(const name of fs.readdir('/nautilus/'+dir)){
            if(name==='.'||name==='..')continue;
            const key=dir+name,path='/nautilus/'+key;
            if(fs.isDir(fs.stat(path).mode))scan(key+'/');
            else if(key.endsWith('.yaml'))originals.set(key,fs.readFile(path,{encoding:'utf8'}));
        }
    }
    scan('');
    let root='/nautilus',base={},current={},creation={};
    function stage(overrides){
        const dest=root==='/tuning-a'?'/tuning-b':'/tuning-a';
        for(const [path,source] of originals){
            fs.mkdirTree(dest+'/'+path.slice(0,Math.max(0,path.lastIndexOf('/'))));
            fs.writeFile(dest+'/'+path,overrides[path]??source);
        }
        return dest;
    }
    function unpack(save){
        if(!save?.startsWith(header))return {};
        const end=save.indexOf('\n');
        if(end<0)throw Error('存档配置头损坏');
        return JSON.parse(new TextDecoder().decode(Uint8Array.from(atob(save.slice(header.length,end)),c=>c.charCodeAt(0))));
    }
    function nextDefaults(){
        try{return JSON.parse(localStorage.getItem(defaultsKey)||'{}');}catch{return {};}
    }
    return {
        originals,
        start(save){
            const stored=unpack(save);
            base={};
            for(const [key,value] of originals){
                if(created(key)||/^templates\/(inventory|equipment|character)\//.test(key))base[key]=value;
            }
            Object.assign(base,save?(stored.base??{}):nextDefaults());
            creation=stored.creation??{};current={...base,...creation};
            if(Object.keys(base).length)root=stage(base);
            return root;
        },
        reapply(game){
            for(const key of ['world.yaml','templates/universe.yaml']){
                if(creation[key])game.applyConfig(stage({...base,[key]:creation[key]}),key);
            }
        },
        setDefault(wasm,path,source){
            const next={...nextDefaults(),[path]:source};
            const probe=new NautilusClient(wasm,42,1n,1n,1,true,stage(next));
            probe.dispose();localStorage.setItem(defaultsKey,JSON.stringify(next));current[path]=source;
            return '已保存为新家园默认值。';
        },
        progress(save){return save.startsWith(header)?save.slice(save.indexOf('\n')+1):save;},
        save(progress){
            if(!Object.keys(base).length)return progress;
            const bytes=new TextEncoder().encode(JSON.stringify({base,creation}));
            let binary='';for(const byte of bytes)binary+=String.fromCharCode(byte);
            return header+btoa(binary)+'\n'+progress;
        },
        read(path){return current[path]??originals.get(path);},
        readDefault(path){return nextDefaults()[path]??originals.get(path);},
        apply(game,path,source){
            const next={...base,[path]:source},candidate=stage(next);
            game.applyConfig(candidate,path);
            if(path==='templates/equipment/catalog.yaml'){
                try{game.validatePose();}catch{
                    game.applyConfig(root,path);
                    throw Error('装备外观与实际武器挂点不匹配，已恢复当前目录');
                }
            }
            current[path]=source;
            if(!created(path)){base=next;root=candidate;}else creation[path]=source;
            if(created(path)||/^templates\/(character|equipment|inventory)\//.test(path)){
                try{localStorage.setItem(defaultsKey,JSON.stringify({...nextDefaults(),[path]:source}));}
                catch{throw Error('本局已应用，浏览器无法保存下次创建的默认值');}
            }
            if(path.startsWith('templates/planet/')||path.endsWith('/actors.yaml'))return '已应用到此后首次进入的星球。';
            if(path==='world.yaml'||path==='templates/universe.yaml')return '运行规则已应用，创建参数用于新的星球或家园。';
            return '已应用到本局游戏。';
        }
    };
}

export async function bindTuning({files,game,wasm,bindings,draw,art,suspend,changed}){
    const adapter=new Map();
    for(const name of game?['camera','input','gear_visual']:[]){
        const path='config/'+name+'.yaml',response=await fetch('./'+path);
        if(!response.ok)throw Error('缺少配置 '+path);
        adapter.set(path,await response.text());
    }
    const dialog=document.createElement('dialog'),select=document.createElement('select'),editor=document.createElement('textarea');
    const status=document.createElement('p'),apply=document.createElement('button'),close=document.createElement('button');
    dialog.id='game-config';dialog.setAttribute('aria-label','游戏配置');select.setAttribute('aria-label','配置文件');editor.setAttribute('aria-label','配置值与字段说明');
    apply.textContent='应用';close.textContent='关闭（F8）';editor.spellcheck=false;
    document.body.append(dialog);dialog.append(select,editor,status,apply,close);
    const drafts=new Map();
    for(const path of [...files.originals.keys(),...adapter.keys()].sort()){
        // 已放置的设施依赖创建时的物品、容量和配方；家园目录只在创建页面编辑。
        if(game&&path==='templates/home/catalog.yaml')continue;
        if(game||path!=='templates/presentation.yaml')select.add(new Option(path,path));
    }
    select.value='world.yaml';
    function read(){editor.value=drafts.get(select.value)??adapter.get(select.value)??(game?files.read(select.value):files.readDefault(select.value));status.textContent='字段说明见 YAML 注释。';}
    select.onchange=read;editor.oninput=()=>drafts.set(select.value,editor.value);close.onclick=()=>dialog.close();
    apply.onclick=()=>{
        try{
            const path=select.value,source=editor.value;
            let message='已应用到当前画面。';
            if(!game)message=files.setDefault(wasm,path,source);
            else if(path==='config/camera.yaml')draw.applyCamera(parseCameraConfig(source));
            else if(path==='config/input.yaml'){
                const defs=parse(source),keys=Object.fromEntries(Object.entries(defs).map(([id,row])=>[id,row.keys]));
                const next=validate(keys,bindings.defaults);
                if(Object.values(defs).some(v=>typeof v.label!=='string'))throw Error('按键名称无效');
                bindings.defaults=next;bindings.current=structuredClone(next);bindings.labels=Object.fromEntries(Object.entries(defs).map(([id,row])=>[id,row.label]));bindings.clear();
            }else if(path==='config/gear_visual.yaml'){
                const previous=parse(adapter.get(path));
                applyGearVisuals(parse(source));
                try{game.validatePose();}catch{applyGearVisuals(previous);throw Error('新的装备外观未通过挂点校验');}
            }
            else if(path==='templates/presentation.yaml'){
                const next=parse(source),original=parse(files.originals.get(path));
                const structural=data=>{
                    const copy=structuredClone(data);
                    for(const row of Object.values(copy.bindings)){
                        delete row.height_m;delete row.rotation_rad;
                        if(row.rig){delete row.rig.grip_offset_m;delete row.rig.grip_rotation_rad;}
                    }
                    return JSON.stringify(copy);
                };
                if(structural(next)!==structural(original))throw Error('素材和骨架绑定需要重新构建');
                if(!art)throw Error('模型尚未载入');
                const previous=parse(adapter.get(path)??files.read(path));
                art.applyPresentation(next.bindings);
                try{game.validatePose();}catch{art.applyPresentation(previous.bindings);throw Error('模型尺寸或握点无效');}
                adapter.set(path,source);
            }else message=files.apply(game,path,source);
            if(adapter.has(path))adapter.set(path,source);
            changed();status.textContent=message;
        }catch(error){status.textContent='配置未完整应用 · '+error.message;}
    };
    const toggle=event=>{
        if(event.code!=='F8')return;
        event.preventDefault();event.stopImmediatePropagation();
        if(event.repeat)return;
        if(dialog.open)dialog.close();
        else{suspend();read();dialog.showModal();}
    };
    window.addEventListener('keydown',toggle,true);
    dialog.dispose=()=>{window.removeEventListener('keydown',toggle,true);dialog.remove();};
    return dialog;
}
