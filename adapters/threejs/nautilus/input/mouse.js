// Pointer Lock 是唯一鼠标模式权威。首次点击只申请锁定，成功后才允许视角/装备输入。
export function bindMouse(canvas,{rotate,primaryAction,selectPlanet,canCapture,onModeChange,onStatus}){
    let locked=false,pending=false,accept=false,secondary=false,requestId=0;
    const actual=()=>document.pointerLockElement===canvas;
    function mode(next){
        if(!next)secondary=false;
        if(locked===next)return;
        locked=next;document.body.classList.toggle('mouse-locked',next);
        onModeChange(next);
        onStatus(next?'鼠标锁定 · Esc 释放':'点击画面锁定鼠标');
    }
    function fail(id){
        if(id!==requestId||!pending)return;
        pending=false;accept=false;
        mode(false);onStatus('无法锁定鼠标 · 点击重试');
    }
    function request(){
        if(pending||actual()||!canCapture())return;
        if(!canvas.requestPointerLock){onStatus('浏览器不支持鼠标锁定 · 使用界面按钮');return;}
        pending=true;accept=true;const id=++requestId;
        onStatus('正在锁定鼠标…');
        try{
            // 部分浏览器返回 Promise，部分通过 pointerlockchange/error 通知。
            const result=canvas.requestPointerLock();
            if(result?.catch)result.catch(()=>fail(id));
        }catch{fail(id);}
    }
    function release(){
        ++requestId;pending=false;accept=false;secondary=false;
        if(actual())document.exitPointerLock();
        mode(false);onStatus('点击画面锁定鼠标');
    }
    document.addEventListener('pointerlockchange',()=>{
        if(actual()){
            if(!accept||!canCapture()){release();return;}
            pending=false;mode(true);
        }else{
            pending=false;accept=false;mode(false);onStatus('点击画面锁定鼠标');
        }
    });
    document.addEventListener('pointerlockerror',()=>fail(requestId));
    canvas.addEventListener('mousedown',e=>{
        if(e.button!==0&&e.button!==2)return;
        // 触屏的兼容鼠标事件不申请 Pointer Lock。
        if(e.sourceCapabilities?.firesTouchEvents)return;
        e.preventDefault();
        if(locked&&actual()){
            if(e.button===0)primaryAction();
            else secondary=true;
            return;
        }
        if(pending||actual()||e.button!==0||!canCapture())return;
        // 解锁的宇宙视角保留点击星球旅行；地表首次点击仅进入游戏。
        if(selectPlanet(e.clientX,e.clientY))return;
        request();
    });
    window.addEventListener('mouseup',e=>{if(e.button===2)secondary=false;});
    canvas.addEventListener('contextmenu',e=>e.preventDefault());
    window.addEventListener('mousemove',e=>{
        if(locked&&actual())rotate(e.movementX,e.movementY);
    });
    window.addEventListener('keydown',e=>{
        if(e.key==='Escape'&&(locked||pending||actual())){e.preventDefault();release();}
    },true);
    window.addEventListener('blur',release);
    document.addEventListener('visibilitychange',()=>{if(document.hidden)release();});
    onStatus('点击画面锁定鼠标');
    return {isLocked:()=>locked&&actual(),isSecondaryHeld:()=>locked&&actual()&&secondary,release};
}
