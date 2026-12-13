const assert=require('node:assert/strict'),path=require('node:path');
const {chromium}=require(path.resolve(process.argv[2],'node_modules/playwright'));
(async()=>{
    const browser=await chromium.launch();
    try{
        const page=await browser.newPage();const errors=[];page.on('pageerror',e=>errors.push(e.message));
        await page.goto('http://127.0.0.1:8080/equipment.html');
        await page.locator('#controls:not([disabled])').waitFor({timeout:30000});
        const attack=()=>page.locator('#attack').textContent();
        const add=async def=>{await page.locator('#definition').selectOption(def);await page.locator('#add').click();};
        const select=def=>page.locator('[data-definition="'+def+'"]').click();
        assert.equal(await attack(),'12');
        await add('iron_sword');await select('iron_sword');await page.locator('#equip').click();
        assert.equal(await attack(),'20');assert.equal(await page.locator('[data-definition="iron_sword"]').count(),0);
        await add('steel_sword');await add('iron_helmet');await add('bread');
        await page.locator('#unequip').click();assert.equal(await attack(),'20');assert.match(await page.locator('#status').textContent(),/槽位不足/);
        await select('steel_sword');await page.locator('#swap').click();assert.equal(await attack(),'27');
        await select('bread');await page.locator('#remove').click();
        await page.locator('#unequip').click();assert.equal(await attack(),'12');
        await page.locator('#slot').selectOption('2');await select('iron_helmet');await page.locator('#equip').click();
        assert.equal(await page.locator('#defense').textContent(),'10');
        await page.locator('#unequip').click();assert.equal(await page.locator('#defense').textContent(),'5');
        assert.deepEqual(errors,[]);console.log('Equipment browser integration smoke passed');
    }finally{await browser.close();}
})().catch(e=>{console.error(e);process.exitCode=1;});
