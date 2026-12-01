const assert=require('node:assert/strict');

// 实际窗口几何与按钮命中；默认界面只有属性卡，打开的背包不覆盖它。
module.exports=async function checkLayout(page){
    const original=page.viewportSize(),sizes=[[1440,900],[1024,680],[920,628],[800,450],[640,360],[390,844],[360,640]];
    async function geometry(active=''){
        const result=await page.evaluate(()=>{
            const rect=selector=>{
                const e=document.querySelector(selector),r=e.getBoundingClientRect(),s=getComputedStyle(e);
                return {left:r.left,right:r.right,top:r.top,bottom:r.bottom,width:r.width,height:r.height,visible:s.display!=='none'&&s.visibility!=='hidden'&&r.width>0&&r.height>0};
            };
            const panel=document.querySelector('.drawer:not([hidden])'),close=panel?.querySelector('[data-close-panel]');
            const r=close?.getBoundingClientRect(),hit=r&&document.elementFromPoint(r.left+r.width/2,r.top+r.height/2);
            const attributeRoot=document.querySelector('#attribute-values'),metricRows=[...attributeRoot.children].map(e=>{
                const r=e.getBoundingClientRect(),icon=e.querySelector('svg').getBoundingClientRect(),value=e.querySelector('output').getBoundingClientRect();
                return {name:e.querySelector('output').dataset.stat,x:r.x,y:r.y,right:r.right,width:r.width,gap:value.left-icon.right};
            });
            const grid=document.querySelector('#item-grid'),cells=[...grid.children].slice(0,11).map(e=>e.getBoundingClientRect().toJSON());
            return {metrics:metricRows,attributeWidth:attributeRoot.getBoundingClientRect().width,portrait:rect('#portrait'),
                resourceCount:document.querySelectorAll('#resource-values .metric').length,
                filters:[...document.querySelectorAll('#item-filters button')].map(e=>e.dataset.filter),
                gridHeight:grid.clientHeight,gridScroll:grid.scrollHeight,cells,
                active:document.querySelector('#hud').dataset.activePanel,width:innerWidth,height:innerHeight,
                overflow:document.documentElement.scrollWidth>innerWidth,stats:rect('#stats'),bag:rect('#inventory-panel'),home:rect('#home-panel'),
                shop:rect('#shop'),canvas:rect('#world-canvas'),closeHit:!close||close===hit||close.contains(hit),
                oldHud:!!document.querySelector('.hud-footer,#art-status,#view-status,.panel-tabs')};
        });
        const label=result.width+'x'+result.height+' '+active;
        const inside=r=>r.left>=-1&&r.top>=-1&&r.right<=result.width+1&&r.bottom<=result.height+1;
        const separate=(a,b)=>a.bottom<=b.top+1||b.bottom<=a.top+1||a.right<=b.left+1||b.right<=a.left+1;
        assert.equal(result.active,active,label);
        assert.equal(result.overflow,false,label+' horizontal overflow');
        assert.equal(result.oldHud,false,label+' obsolete persistent HUD');
        assert.ok(result.stats.visible&&inside(result.stats),label+' character card');
        assert.ok(result.portrait.visible&&result.portrait.right<=result.metrics[0].x,label+' portrait');
        assert.deepEqual(result.metrics.map(m=>m.name),['level','health','attack','defense','speed','stamina'],label+' reference attribute order');
        for(let i=0;i<6;i++){
            const m=result.metrics[i],first=result.metrics[i%2];
            assert.ok(Math.abs(m.x-first.x)<1&&Math.abs(m.width-first.width)<1,label+' same column width');
            assert.ok(m.gap>=0&&m.gap<=Math.max(48,result.width*.045),label+' attribute value too far from icon');
        }
        assert.ok(result.metrics[4].right<=result.metrics[5].x,label+' movement speed must not span columns');
        assert.ok(result.stats.width-result.portrait.width-result.attributeWidth<Math.max(65,result.height*.065),label+' unnecessary card width');
        assert.ok(Math.abs(result.canvas.width-result.width)<1&&Math.abs(result.canvas.height-result.height)<1,label+' canvas fills window');
        assert.equal(result.bag.visible,active==='inventory',label+' bag visibility');
        assert.equal(result.home.visible,active==='home',label+' workbench visibility');
        assert.equal(result.shop.visible,active==='shop',label+' shop visibility');
        const p=active==='inventory'?result.bag:active==='home'?result.home:active==='shop'?result.shop:null;
        if(p)assert.ok(inside(p)&&separate(p,result.stats)&&result.closeHit,label+' panel bounds, no overlap, close reachable');
        if(active==='inventory'){
            assert.equal(result.resourceCount,5,label+' resource strip');
            assert.deepEqual(result.filters,['all','armor','resource','food','weapon','other'],label+' filter order');
            const c=result.cells;
            assert.equal(c.length,11,label+' item cells');
            for(let i=1;i<5;i++)assert.ok(Math.abs(c[i].top-c[0].top)<1&&c[i].left>c[i-1].left,label+' five columns');
            assert.ok(Math.abs(c[5].left-c[0].left)<1&&c[5].top>c[0].bottom,label+' second row');
            assert.ok(Math.abs(result.gridHeight-(c[9].bottom-c[0].top))<=5,label+' two visible rows');
            assert.ok(result.gridScroll>result.gridHeight,label+' full inventory remains scrollable');
        }
    }
    try{
        for(const [width,height] of sizes){
            await page.setViewportSize({width,height});
            await page.evaluate(()=>new Promise(resolve=>requestAnimationFrame(()=>requestAnimationFrame(resolve))));
            await geometry();
            await page.keyboard.press('b');
            await page.waitForFunction(()=>document.querySelector('#hud').dataset.activePanel==='inventory');
            await geometry('inventory');
            assert.equal(await page.locator('#equipment-slots .equipment-slot').count(),7);
            await page.locator('#item-grid .item-cell').last().scrollIntoViewIfNeeded();
            await page.keyboard.press('b');await geometry();
            await page.keyboard.press('h');await geometry('home');
            await page.locator('#removeBuilding').scrollIntoViewIfNeeded();
            await page.keyboard.press('t');await geometry('shop');
            await page.locator('#buyTool').scrollIntoViewIfNeeded();
            await page.locator('#shop [data-close-panel]').click();await geometry();
        }
        await page.setViewportSize({width:390,height:640});
        await page.keyboard.press('m');
        await page.locator('#star-close').scrollIntoViewIfNeeded();await page.click('#star-close');
        assert.equal(await page.locator('#universe-menu').isVisible(),false);
        console.log('Nautilus reference HUD: intrinsic attribute widths, six fixed positions, five-by-two item grid, seven viewport sizes passed');
    }finally{await page.setViewportSize(original);}
};
