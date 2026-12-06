const assert=require('node:assert/strict');
const path=require('node:path');
const {chromium}=require(path.resolve(process.argv[2],'node_modules/playwright'));

(async()=>{
    const browser=await chromium.launch({args:['--use-gl=angle','--use-angle=swiftshader','--enable-unsafe-swiftshader']});
    try{
        const page=await browser.newPage();
        const errors=[];
        page.on('pageerror',error=>errors.push(error.message));
        await page.goto(process.argv[3]||'http://127.0.0.1:8080/nautilus/');
        if(process.env.NAUTILUS_WEB_TICKET){
            await page.locator('#address').fill(process.env.NAUTILUS_WEB_ADDRESS||'ws://127.0.0.1:28780');
            await page.locator('#ticket').fill(process.env.NAUTILUS_WEB_TICKET);
            for(let i=0;i<2;i++){
                await page.locator('#login button').click();
                await page.waitForSelector('#controls:visible');
                assert.match(await page.locator('#status').textContent(),/在线 [1-9]/);
                await page.keyboard.down('KeyD');
                await page.waitForTimeout(300);
                await page.keyboard.up('KeyD');
                await page.locator('#leave').click();
            }
        }
        await page.locator('#ticket').fill('0'.repeat(32));
        await page.locator('#address').fill('ws://127.0.0.1:28699');
        await page.locator('#login button').click();
        await page.waitForFunction(()=>/断开|超时/.test(document.querySelector('#status').textContent));
        assert(await page.locator('#login').isVisible());
        assert(await page.locator('#controls').isHidden());
        assert.equal(await page.evaluate(()=>localStorage.getItem('nautilus.world')),null);
        assert.deepEqual(errors,[]);
        console.log('Nautilus online-only entry smoke OK');
    }finally{await browser.close();}
})().catch(error=>{console.error(error);process.exitCode=1;});
