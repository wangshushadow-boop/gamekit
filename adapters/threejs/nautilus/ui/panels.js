// 小窗口只展开一个面板；大窗口保留用户自己的折叠选择。
export function createPanels(hud){
    const panels={
        home:{button:hud.querySelector('#toggle-home'),content:hud.querySelector('#home-panel'),details:hud.querySelector('#home-details')},
        shop:{button:hud.querySelector('#toggle-shop'),content:hud.querySelector('#shop'),details:hud.querySelector('#shop')}
    };
    let compact=false,active='',desktopOpen={home:true,shop:true};
    function select(name){
        active=compact&&panels[name]?name:'';
        hud.dataset.activePanel=active;
        for(const [id,panel] of Object.entries(panels)){
            panel.button.setAttribute('aria-expanded',String(active===id));
            if(compact&&active===id){
                panel.details.open=true;
                panel.content.scrollTop=0;
            }
        }
    }
    for(const [name,panel] of Object.entries(panels)){
        panel.button.onclick=()=>select(active===name?'':name);
    }
    function setCompact(next){
        if(next===compact)return;
        if(next){
            for(const [id,panel] of Object.entries(panels))desktopOpen[id]=panel.details.open;
            compact=true;select('');
        }else{
            compact=false;select('');
            for(const [id,panel] of Object.entries(panels))panel.details.open=desktopOpen[id];
        }
    }
    return {setCompact,close:()=>select('')};
}
