// 仅拥有界面开关状态；任何物品、属性和玩法仍由 C++ 提供。
export function bindLayout(hud){
    const panels=new Map([['inventory',hud.querySelector('#inventory-panel')],['home',hud.querySelector('#home-panel')],['shop',hud.querySelector('#shop')]]);
    let active='';
    function show(name){
        active=panels.has(name)?name:'';
        hud.dataset.activePanel=active;
        for(const [key,panel] of panels)panel.hidden=key!==active;
    }
    for(const button of hud.querySelectorAll('[data-close-panel]'))button.onclick=()=>show('');
    show('');
    return {active:()=>active,isOpen:()=>!!active,show,close:()=>show(''),
        toggle:name=>show(active===name?'':name)};
}
