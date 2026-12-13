// 公共物理键协议：不依赖游戏动作或 DOM。
export const namedKeys=['ArrowUp','ArrowDown','ArrowLeft','ArrowRight','Shift','Ctrl','Alt','Space','Tab','Home','End','PageUp','PageDown','Insert','Delete','Backspace','Minus','Equal','BracketLeft','BracketRight','Backslash','Semicolon','Quote','Comma','Period','Slash','Backquote'];
export const mouseKeys=['MouseLeft','MouseMiddle','MouseRight','MouseBack','MouseForward'];
export function validKey(key){return typeof key==='string'&&(/^(Key[A-Z]|Digit[0-9]|F([1-9]|1[0-2]))$/.test(key)||namedKeys.includes(key)||mouseKeys.includes(key));}
export function keyboardToken(code){return /^(Shift|Control|Alt)(Left|Right)$/.test(code)?({Shift:'Shift',Control:'Ctrl',Alt:'Alt'}[code.replace(/Left|Right/,'')]):code;}
export function parse(text){return JSON.parse(text.replace(/^\s*#.*$/gm,''));}
export function validate(value,defaults){
    if(!value||typeof value!=='object'||Array.isArray(value)||Object.keys(value).length!==Object.keys(defaults).length)throw Error('动作集合不匹配');
    const seen=new Set();
    for(const action of Object.keys(defaults)){
        const keys=value[action];
        if(!Array.isArray(keys)||keys.length>2)throw Error('无效绑定：'+action);
        for(const k of keys){if(!validKey(k)||seen.has(k))throw Error('无效或重复按键：'+k);seen.add(k);}
    }
    return structuredClone(value);
}
export function assign(draft,action,index,key,replace=false){
    if(!validKey(key))throw Error('不支持此按键');
    const next=structuredClone(draft);
    const owner=Object.keys(next).find(a=>next[a].includes(key));
    // 同一动作的两个槽互换，不误删原有备用键。
    if(owner===action){
        const previous=next[action].indexOf(key);
        if(index<next[action].length)[next[action][previous],next[action][index]]=[next[action][index],key];
        return next;
    }
    if(owner&&!replace)return null;
    if(owner)next[owner]=next[owner].filter(k=>k!==key);
    if(index<next[action].length)next[action][index]=key;else next[action].push(key);
    return next;
}
export class InputBindings{
    constructor(definitions,storageKey){
        this.labels=Object.fromEntries(Object.entries(definitions).map(([a,v])=>[a,v.label]));
        this.defaults=Object.fromEntries(Object.entries(definitions).map(([a,v])=>[a,v.keys]));
        this.defaults=validate(this.defaults,this.defaults);
        this.storageKey=storageKey;this.current=structuredClone(this.defaults);this.held=new Map();
        try{const raw=localStorage.getItem(storageKey);if(raw)this.current=validate(parse(raw),this.defaults);}catch{this.loadWarning='个人键位无效，已使用默认值';}
    }
    action(key){return Object.keys(this.current).find(a=>this.current[a].includes(key));}
    down(key,source){const action=this.action(key);if(action)this.held.set(source,action);return action;}
    up(source){const action=this.held.get(source);this.held.delete(source);return action;}
    pressed(action){return [...this.held.values()].includes(action);}
    clear(mouseOnly=false){if(!mouseOnly)this.held.clear();else for(const source of this.held.keys())if(source.startsWith('Mouse'))this.held.delete(source);}
    save(value){
        const next=validate(value,this.defaults);
        // 恢复默认后不保留一份过时的个人布局。
        if(Object.keys(next).every(action=>JSON.stringify(next[action])===JSON.stringify(this.defaults[action])))
            localStorage.removeItem(this.storageKey);
        else localStorage.setItem(this.storageKey,JSON.stringify(next));
        this.current=next;this.clear();
    }
}
