import {createPanels} from './panels.js';

// 观察实际 HUD 尺寸，而不是用户设备类型；嵌入窗口、横竖屏都走同一逻辑。
export function bindLayout(hud){
    const panels=createPanels(hud);
    let mode='',space=false;
    function update(){
        const {width,height}=hud.getBoundingClientRect();
        const next=width>=1000&&height>=650?'desktop':'compact';
        if(next===mode)return;
        mode=next;hud.dataset.layout=mode;
        panels.setCompact(mode==='compact');
    }
    const observer=new ResizeObserver(update);
    observer.observe(hud);update();
    function setSpace(next){
        if(space===next)return;
        space=next;
        document.body.classList.toggle('space-view',space);
        if(space)panels.close();
    }
    return {setSpace,dispose:()=>observer.disconnect()};
}
