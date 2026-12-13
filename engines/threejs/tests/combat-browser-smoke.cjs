const assert=require('node:assert/strict'),path=require('node:path');
const {chromium}=require(path.resolve(process.argv[2],'node_modules/playwright'));
(async()=>{
    const browser=await chromium.launch({args:['--use-gl=angle','--use-angle=swiftshader','--enable-unsafe-swiftshader']});
    try{
        const page=await browser.newPage({viewport:{width:1440,height:1000}});
        const errors=[];page.on('pageerror',e=>errors.push(e.message));
        await page.goto('http://127.0.0.1:8080/demo.html');
        await page.locator('#combat-actions:not([disabled])').waitFor({timeout:30000});
        const text=id=>page.locator('#'+id).textContent(),click=id=>page.locator('#'+id).click();
        const select=def=>page.locator('[data-definition="'+def+'"]').click();
        assert.equal(await text('enemy-health'),'100 / 100');
        await click('attack-enemy');assert.equal(await text('enemy-health'),'100 / 100');assert.match(await text('status'),/未命中/);
        await click('forward');await click('forward');
        await click('attack-enemy');assert.equal(await text('last-damage'),'7');assert.equal(await text('enemy-health'),'93 / 100');
        await select('iron_sword');await click('equip');
        await click('attack-enemy');assert.equal(await text('last-damage'),'15');assert.equal(await text('enemy-health'),'78 / 100');
        await select('steel_sword');await click('swap');
        await click('attack-enemy');assert.equal(await text('last-damage'),'22');assert.equal(await text('enemy-health'),'56 / 100');
        await click('enemy-attack');assert.equal(await text('health'),'93 / 100');
        await select('iron_helmet');await click('equip');
        await click('enemy-attack');assert.equal(await text('last-damage'),'2');assert.equal(await text('health'),'91 / 100');
        await click('attack-enemy');await click('attack-enemy');await click('attack-enemy');
        assert.equal(await text('enemy-health'),'0 / 100');assert.equal(await text('enemy-status'),'死亡');assert.equal(await text('last-damage'),'12');
        assert.equal(await page.locator('#attack-enemy').isDisabled(),true);
        assert.deepEqual(errors,[]);console.log('Combat + Character + Equipment browser integration passed');
    }finally{await browser.close();}
})().catch(e=>{console.error(e);process.exitCode=1;});
