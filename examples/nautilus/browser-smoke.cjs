const assert = require('node:assert/strict');
const path = require('node:path');
const {chromium} = require(path.resolve(process.argv[2], 'node_modules/playwright'));

(async () => {
    const browser = await chromium.launch({args:['--use-angle=swiftshader','--enable-unsafe-swiftshader']});
    try {
        const page=await browser.newPage({viewport:{width:1024,height:680}});
        const errors=[];
        page.on('pageerror',e=>errors.push(e.message));
        await page.goto(process.argv[3] || 'http://127.0.0.1:8080/nautilus/');
        await page.waitForFunction(()=>document.querySelector('#stats').textContent.includes('生命'));
        // 观察渲染所用的相机，避免把动物动画导致的画面变化误判成环视成功。
        await page.evaluate(async()=>{
            const {PerspectiveCamera}=await import('../vendor/three.module.js');
            const update=PerspectiveCamera.prototype.updateMatrixWorld;
            PerspectiveCamera.prototype.updateMatrixWorld=function(force){
                window.testCamera=this;
                return update.call(this,force);
            };
        });
        await page.waitForFunction(()=>!!window.testCamera);
        const before=await page.evaluate(()=>window.testCamera.position.toArray());
        await page.mouse.move(430,300);
        await page.mouse.down({button:'right'});
        await page.mouse.move(650,400,{steps:8});
        await page.mouse.up({button:'right'});
        await page.waitForFunction(([x,y])=>Math.abs(testCamera.position.x-x)>2 && testCamera.position.y>y+1,before);
        await page.mouse.wheel(0,-1500);
        await page.waitForFunction(()=>testCamera.position.distanceTo({x:0,y:31,z:-1.2})<5);
        await page.click('#interact');
        await page.waitForFunction(()=>document.querySelector('#stats').textContent.includes('浆果 1'));
        await page.click('#plant');
        await page.waitForFunction(()=>document.querySelector('#message').textContent.includes('已种下'));
        await page.reload();
        await page.waitForFunction(()=>document.querySelector('#stats').textContent.includes('生命'));
        assert.equal(await page.evaluate(()=>JSON.parse(localStorage.getItem('nautilus.island.v1')).bushes.length),2);
        await page.keyboard.down('w');
        await page.waitForTimeout(700);
        await page.keyboard.up('w');
        await page.click('#attack');
        assert.ok(await page.evaluate(()=>Math.abs(JSON.parse(localStorage.getItem('nautilus.island.v1')).player.p[2])>0));
        // 独立会话使用同一份 WASM；固定初始站位，验证绕星一周、喂食和战斗状态。
        const checks=await page.evaluate(async()=>{
            const {Island}=await import('./island.js');
            const {origin,advance,place}=await import('./sphere.js');
            const config=await (await fetch('./world.json')).json();
            const combat=new CombatClient(await createCombatModule());
            const game=new Island(config,combat,combat.load('/combat/example.yaml','melee_basic'));
            const traveler=origin();
            for(let i=0;i<1000;i++)advance(traveler,2*Math.PI/1000);
            game.interact();
            game.player.p=game.animals[0].p;
            game.interact();
            game.player=Object.assign(place(4,-5,config.radius),{hp:config.player_health});
            const beast=game.animals[1];
            const {toward}=await import('./sphere.js');
            game.player.f=toward(game.player.p,beast.p);
            game.attack();
            for(let i=0;i<10;i++)game.tick(.02,0,0);
            const warned=beast.mode==='windup';
            for(let i=0;i<80;i++)game.tick(.02,0,0);
            return [traveler.p[1]>.999999,game.friendship===1,warned,game.player.hp<config.player_health];
        });
        assert.deepEqual(checks,[true,true,true,true]);
        assert.deepEqual(errors,[]);
        if(process.argv[4])await page.screenshot({path:process.argv[4]});
        console.log('Nautilus browser gameplay and save checks passed');
    } finally { await browser.close(); }
})().catch(e=>{console.error(e);process.exitCode=1;});
