const assert=require('node:assert/strict');

// 在真实游戏页面检查几何边界和鼠标命中，而不是仅断言 CSS 类名。
module.exports=async function checkLayout(page){
    const original=page.viewportSize();
    const modes=[
        [1440,900,'desktop'],[920,628,'compact'],[800,450,'compact'],
        [640,360,'compact'],[390,844,'compact'],[360,640,'compact'],[1024,680,'desktop']
    ];
    async function geometry(mode,active=''){
        const result=await page.evaluate(({mode,active})=>{
            const hud=document.querySelector('#hud');
            const rect=selector=>{
                const e=document.querySelector(selector),r=e.getBoundingClientRect(),s=getComputedStyle(e);
                return {left:r.left,right:r.right,top:r.top,bottom:r.bottom,width:r.width,height:r.height,
                    visible:s.display!=='none'&&s.visibility!=='hidden'&&r.width>0&&r.height>0};
            };
            const header=rect('.hud-header'),footer=rect('.hud-footer'),home=rect('#home-panel'),shop=rect('#shop'),
                tabs=rect('.panel-tabs'),canvas=rect('canvas');
            const controls=[...document.querySelectorAll('.controls button,.view-actions button')].map(e=>{
                const r=e.getBoundingClientRect(),hit=document.elementFromPoint(r.left+r.width/2,r.top+r.height/2);
                return {name:e.textContent,rect:{left:r.left,right:r.right,top:r.top,bottom:r.bottom},hit:hit===e||e.contains(hit)};
            });
            return {mode:hud.dataset.layout,active:hud.dataset.activePanel,width:innerWidth,height:innerHeight,
                overflow:document.documentElement.scrollWidth>innerWidth,header,footer,home,shop,tabs,canvas,controls};
        },{mode,active});
        const label=result.width+'x'+result.height+' '+mode+' '+active;
        const inside=r=>r.left>=-1&&r.top>=-1&&r.right<=result.width+1&&r.bottom<=result.height+1;
        const separate=(a,b)=>a.bottom<=b.top+1||b.bottom<=a.top+1||a.right<=b.left+1||b.right<=a.left+1;
        assert.equal(result.mode,mode,label);
        assert.equal(result.active,active,label);
        assert.equal(result.overflow,false,label+' horizontal overflow');
        assert.ok(Math.abs(result.canvas.width-result.width)<1&&Math.abs(result.canvas.height-result.height)<1,label+' canvas fills window');
        assert.ok(inside(result.header)&&inside(result.footer)&&separate(result.header,result.footer),label+' header/footer');
        for(const c of result.controls){assert.ok(inside(c.rect)&&c.hit,label+' inaccessible control '+c.name);}
        if(mode==='desktop'){
            assert.ok(result.home.visible&&result.shop.visible,label+' desktop panels');
            assert.ok(inside(result.home)&&inside(result.shop),label+' panel bounds');
            assert.ok(separate(result.home,result.header)&&separate(result.home,result.footer)&&separate(result.shop,result.footer),label+' panel overlap');
        }else{
            assert.ok(result.tabs.visible&&inside(result.tabs)&&separate(result.tabs,result.header)&&separate(result.tabs,result.footer),label+' tabs');
            assert.equal(result.home.visible,active==='home',label+' workbench');
            assert.equal(result.shop.visible,active==='shop',label+' shop');
            const panel=active==='home'?result.home:active==='shop'?result.shop:null;
            if(panel)assert.ok(inside(panel)&&separate(panel,result.header)&&separate(panel,result.footer)&&separate(panel,result.tabs),label+' drawer bounds');
        }
    }
    try{
        for(const [width,height,mode] of modes){
            await page.setViewportSize({width,height});
            await page.waitForFunction(m=>document.querySelector('#hud').dataset.layout===m,mode);
            // 等待一次实际布局与画布尺寸更新。
            await page.evaluate(()=>new Promise(resolve=>requestAnimationFrame(()=>requestAnimationFrame(resolve))));
            await geometry(mode);
            if(mode==='compact'){
                await page.click('#toggle-home');
                assert.equal(await page.locator('#toggle-home').getAttribute('aria-expanded'),'true');
                await geometry(mode,'home');
                // 所有工作台功能都可滚动访问，不能被固定页脚截断。
                await page.locator('#removeBuilding').scrollIntoViewIfNeeded();
                const reachable=await page.locator('#removeBuilding').evaluate(e=>{
                    const r=e.getBoundingClientRect(),p=document.querySelector('#home-panel').getBoundingClientRect();
                    return r.top>=p.top-1&&r.bottom<=p.bottom+1;
                });
                assert.ok(reachable,width+'x'+height+' 工作台底部操作不可达');
                await page.click('#toggle-shop');await geometry(mode,'shop');
                assert.equal(await page.locator('#toggle-home').getAttribute('aria-expanded'),'false');
                await page.locator('#equipTool').scrollIntoViewIfNeeded();
                await page.click('#toggle-shop');await geometry(mode);
            }
        }
        // 窄屏星图必须能滚动到返回按钮，不受固定 HUD 的尺寸影响。
        await page.setViewportSize({width:390,height:640});
        await page.waitForFunction(()=>document.querySelector('#hud').dataset.layout==='compact');
        await page.click('#new-planet');
        await page.locator('#star-close').scrollIntoViewIfNeeded();
        await page.click('#star-close');
        assert.equal(await page.locator('#universe-menu').isVisible(),false);
        console.log('Nautilus responsive HUD: seven window sizes, compact panels and star map passed');
    }finally{
        await page.setViewportSize(original);
        await page.waitForFunction(()=>document.querySelector('#hud').dataset.layout==='desktop');
    }
};
