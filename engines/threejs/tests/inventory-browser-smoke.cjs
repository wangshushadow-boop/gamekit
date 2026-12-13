const assert=require('node:assert/strict');
const path=require('node:path');
const {chromium}=require(path.resolve(process.argv[2],'node_modules/playwright'));
(async()=>{
    const browser=await chromium.launch();
    try{
        const page=await browser.newPage();
        const errors=[];page.on('pageerror',e=>errors.push(e.message));
        await page.goto('http://127.0.0.1:8080/inventory.html');
        await page.locator('#controls:not([disabled])').waitFor({timeout:30000});
        await page.locator('#quantity').fill('25');await page.locator('#add-a').click();
        assert.match(await page.locator('#info-a').textContent(),/2\/6 槽 · 5000/);
        await page.locator('#slots-a button').first().click();
        await page.locator('#quantity').fill('5');await page.locator('#transfer').click();
        assert.match(await page.locator('#info-b').textContent(),/1\/6 槽 · 1000/);
        assert.match(await page.locator('#info-a').textContent(),/4000/);
        await page.locator('#slots-b button').first().click();await page.locator('#remove').click();
        assert.match(await page.locator('#info-b').textContent(),/0\/6 槽 · 0/);
        assert.deepEqual(errors,[]);
        console.log('Inventory browser smoke passed');
    }finally{await browser.close();}
})().catch(e=>{console.error(e);process.exitCode=1;});
