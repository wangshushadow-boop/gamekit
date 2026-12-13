const assert=require('node:assert/strict');
const path=require('node:path');
const {chromium}=require(path.resolve(process.argv[2],'node_modules/playwright'));

(async()=>{
    const browser=await chromium.launch({executablePath:process.env.BROWSER_EXE,args:['--allow-loopback-in-peer-connection','--force-webrtc-ip-handling-policy=default_public_interface_only','--use-gl=angle','--use-angle=swiftshader','--enable-unsafe-swiftshader']});
    try{
        const page=await browser.newPage();
        const errors=[];
        page.on('pageerror',error=>errors.push(error.message));
        await page.goto(process.argv[3]||'http://127.0.0.1:8080/nautilus/');
        await page.locator('#character-name').fill('Nautilus browser smoke');
        if(process.env.NAUTILUS_WEB_TICKET){
            await page.locator('#address').fill(process.env.NAUTILUS_WEB_ADDRESS||'ws://127.0.0.1:28777');
            await page.locator('#ticket').fill(process.env.NAUTILUS_WEB_TICKET);
            const join=async()=>{
                await page.locator('#login button').click();
                await page.waitForSelector('#controls:visible');
            };
            const purchase=async()=>{
                const entry=await page.evaluate(()=>{
                    document.querySelector('[data-act="7"]').click();
                    return Object.entries(localStorage).find(([k])=>k.endsWith('.pending'));
                });
                assert(entry);
                await page.waitForFunction(key=>!localStorage.getItem(key),entry[0]);
                assert.match(await page.locator('#status').textContent(),/资产事务结果 0/);
                return entry;
            };
            await join();
            assert.match(await page.locator('#status').textContent(),/本实例 [1-9]/);
            await page.keyboard.press('F10');
            const settings=page.locator('#input-settings');
            await settings.locator('[data-action="walk_forward"][data-slot="0"]').click();
            await page.keyboard.press('KeyJ');
            await settings.getByText('保存应用').click();
            await page.waitForFunction(()=>document.querySelector('#input-hint').textContent.startsWith('J '));
            const home=await page.locator('#destinations').inputValue();
            const record=await purchase();
            const gold=async()=>Number((await page.locator('#status').textContent()).match(/金币 (\d+)/)[1]);
            const balance=await gold();
            const dungeon=await page.locator('#destinations option').evaluateAll(opts=>opts.find(o=>o.text.startsWith('副本')).value);
            await page.selectOption('#destinations',dungeon);
            // 同一帧先旅行再制作，后一条不得持久化。
            await page.evaluate(()=>{
                document.querySelector('#travel').click();
                document.querySelector('#craft').click();
            });
            await page.waitForFunction(()=>document.querySelector('#status').textContent.startsWith('副本'));
            assert.equal(await page.evaluate(key=>localStorage.getItem(key),record[0]),null);
            await page.locator('#leave').click();
            // 模拟原地表已经扣款、客户端未清理回执就退出的档案。
            await page.evaluate(([key,value])=>localStorage.setItem(key,value),record);
            await join();
            await page.waitForFunction(key=>!localStorage.getItem(key),record[0]);
            assert.match(await page.locator('#status').textContent(),/^副本.*资产事务结果 0/);
            await page.selectOption('#destinations',home);
            await page.locator('#travel').click();
            await page.waitForFunction(()=>document.querySelector('#status').textContent.startsWith('星球'));
            assert.equal(await gold(),balance);
            await purchase();
            assert(await gold()<balance);
            await page.keyboard.down('KeyD');
            await page.waitForTimeout(300);
            await page.keyboard.up('KeyD');
            await page.locator('#leave').click();
        }
        await page.locator('#ticket').fill('0'.repeat(32));
        await page.locator('#address').fill('ws://127.0.0.1:28699');
        await page.locator('#login button').click();
        await page.waitForFunction(()=>/断开|超时/.test(document.querySelector('#status').textContent));
        assert(await page.locator('#login').isVisible());
        assert(await page.locator('#controls').isHidden());
        assert.equal(await page.locator('#input-settings').count(),process.env.NAUTILUS_WEB_TICKET?1:0);
        assert.deepEqual(errors,[]);
        console.log('Nautilus online-only entry smoke OK');
    }finally{await browser.close();}
})().catch(error=>{console.error(error);process.exitCode=1;});
