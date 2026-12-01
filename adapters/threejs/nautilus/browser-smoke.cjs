const assert=require('node:assert/strict'),path=require('node:path'),fs=require('node:fs');
const NautilusClient=require('./nautilus-client.js');
const {chromium}=require(path.resolve(process.argv[2],'node_modules/playwright'));
(async()=>{
    const browser=await chromium.launch({args:['--use-gl=angle','--use-angle=swiftshader','--enable-unsafe-swiftshader']});
    try{
        const page=await browser.newPage({viewport:{width:1024,height:680}});
        const errors=[];page.on('pageerror',e=>{errors.push(e.message);console.error('page error:',e.message);});
        page.on('console',msg=>{if(msg.type()==='warning'||msg.type()==='error')console.log('browser:',msg.text());});
        // 普通鼠标拖动回退路径；真实 Pointer Lock 需要人工验证。
        await page.addInitScript(()=>{
            Object.defineProperty(HTMLCanvasElement.prototype,'requestPointerLock',{value:undefined,configurable:true});
            // 在新页面启动前改测试站位，避免旧页面 pagehide 自动保存覆盖它。
            if(sessionStorage.getItem('test-restore-universe')){
                localStorage.setItem('nautilus.universe.v1',sessionStorage.getItem('test-restore-universe'));
                sessionStorage.removeItem('test-restore-universe');
            }
        });
        await page.goto(process.argv[3]||'http://127.0.0.1:8080/nautilus/');
        await page.locator('#planet-seed').fill('42');
        await page.locator('[data-style="1"]').click();
        await page.waitForFunction(()=>document.querySelector('#stats').textContent.includes('生命'));
        // 游戏开始时模型已完成加载，直接断言并报告真实失败项，不等待无意义的超时。
        assert.match(await page.locator('#art-status').textContent(),/19\/19/);
        await page.evaluate(async()=>{
            const {PerspectiveCamera}=await import('../vendor/three.module.js');
            const update=PerspectiveCamera.prototype.updateMatrixWorld;
            PerspectiveCamera.prototype.updateMatrixWorld=function(force){window.testCamera=this;return update.call(this,force);};
        });
        await page.waitForFunction(()=>!!window.testCamera);
        const before=await page.evaluate(()=>window.testCamera.position.toArray());
        await page.mouse.move(430,300);await page.mouse.down({button:'right'});
        await page.mouse.move(650,400,{steps:8});await page.mouse.up({button:'right'});
        await page.waitForFunction(([x,y])=>Math.abs(testCamera.position.x-x)>2&&testCamera.position.y>y+1,before);
        await page.mouse.wheel(0,-1500);
        await page.waitForFunction(()=>testCamera.position.distanceTo({x:0,y:31,z:-1.2})<5);
        await page.click('#interact');
        await page.waitForFunction(()=>document.querySelector('#stats').textContent.includes('浆果 1'));
        await page.click('#sellBerry');
        await page.waitForFunction(()=>document.querySelector('#stats').textContent.includes('金币 23'));
        await page.click('#buySeed');
        await page.waitForFunction(()=>document.querySelector('#stats').textContent.includes('种子 1'));
        await page.click('#plant');
        await page.waitForFunction(()=>document.querySelector('#message').textContent.includes('已种下'));
        await page.waitForFunction(()=>localStorage.getItem('nautilus.universe.v1')?.includes('merchant_seeds: 29'));
        await page.click('#buyTool');
        await page.waitForFunction(()=>document.querySelector('#stats').textContent.includes('金币 6'));
        await page.click('#equipTool');
        await page.waitForFunction(()=>document.querySelector('#shop-info').textContent.includes('攻击 9'));
        await page.waitForFunction(()=>localStorage.getItem('nautilus.universe.v1')?.includes('tool_equipped: 1'));
        // 读取真实存档，向出生点后方空地转身，避免时间敏感的自动转向测试。
        // 用真实 C++ 输入转身，测试存档往返，不直接伪造业务数据。
        const site=path.resolve('build/web/site/nautilus'),module=await require(path.join(site,'nautilus.js'))({wasmBinary:fs.readFileSync(path.join(site,'nautilus.wasm'))});
        const client=new NautilusClient(module,1,1n,1n,0,true);
        const load=async()=>client.restoreUniverse(await page.evaluate(()=>localStorage.getItem('nautilus.universe.v1')));
        await load();
        assert.equal(client.snapshot().bush_count,2);
        client.input(0,1,0,0);
        for(let n=0;n<300&&client.snapshot().player.f[2]<.995;n++)client.update(20);
        client.pause();assert.ok(client.snapshot().player.f[2]>.99);
        await page.evaluate(text=>sessionStorage.setItem('test-restore-universe',text),client.saveUniverse());
        await page.reload();
        await page.waitForFunction(()=>document.querySelector('#stats').textContent.includes('生命'));
        await load();assert.equal(client.snapshot().bush_count,2);
        assert.match(await page.locator('#stats').textContent(),/金币 6/);
        assert.match(await page.locator('#shop-info').textContent(),/攻击 9/);
        await page.click('#gatherWood');
        await page.waitForFunction(()=>document.querySelector('#home-info').textContent.includes('木材 1'));
        await page.click('#gatherStone');
        await page.waitForFunction(()=>document.querySelector('#home-info').textContent.includes('石料 1'));
        await page.click('#craftBench');
        await page.waitForFunction(()=>document.querySelector('#home-info').textContent.includes('长椅 1'));
        await page.click('#placeBench');
        await page.waitForFunction(()=>document.querySelector('#home-info').textContent.includes('已摆放 1'));
        await page.waitForFunction(()=>localStorage.getItem('nautilus.universe.v1')?.includes('next_building_id: 2'));
        await page.reload();
        await page.waitForFunction(()=>document.querySelector('#home-info').textContent.includes('已摆放 1'));
        await page.keyboard.down('w');
        await page.waitForTimeout(700);await page.keyboard.up('w');
        await page.click('#attack');
        await page.waitForTimeout(400);await load();
        const home=client.universe().home_planet_id,target=client.planets().find(p=>p.status===0&&p.style===2);
        assert.ok(target);assert.equal(client.snapshot().planet.style,1);assert.equal(client.snapshot().planet.seed,42);
        await page.click('#new-planet');
        await page.locator('#star-filter').selectOption('0');
        await page.locator('[data-planet-id="'+target.id+'"]').click();
        await page.click('#star-visit');
        await page.waitForFunction(()=>document.querySelector('#planet-info').textContent.includes('海洋')&&document.querySelector('#planet-info').textContent.includes('访客'));
        assert.match(await page.locator('#stats').textContent(),/金币 6/);
        await page.click('#new-planet');
        await page.locator('[data-planet-id="'+target.id+'"]').click();
        page.once('dialog',dialog=>dialog.accept());
        await page.click('#star-claim');
        await page.waitForFunction(()=>document.querySelector('#planet-info').textContent.includes('家园')&&document.querySelector('#planet-info').textContent.includes('海洋'));
        await load();assert.equal(client.universe().home_planet_id,target.id);
        assert.equal(client.planets().find(p=>p.id===home).status,2);
        await page.click('#new-planet');
        await page.locator('[data-planet-id="'+home+'"]').click();
        await page.click('#star-visit');
        await page.waitForFunction(()=>document.querySelector('#home-info').textContent.includes('已摆放 1')&&document.querySelector('#planet-info').textContent.includes('访客'));
        client.dispose();
        assert.deepEqual(errors,[]);
        if(process.argv[4])await page.screenshot({path:process.argv[4]});
        console.log('Nautilus C++ browser gameplay passed');
    }finally{await browser.close();}
})().catch(e=>{console.error(e);process.exitCode=1;});
