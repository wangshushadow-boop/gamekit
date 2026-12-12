const fs = require('node:fs');
const path = require('node:path');
const {chromium} = require(path.resolve(process.argv[2], 'node_modules/playwright'));

(async () => {
    const browser = await chromium.launch({executablePath:process.env.BROWSER_EXE,args:['--allow-loopback-in-peer-connection','--force-webrtc-ip-handling-policy=default_public_interface_only','--use-gl=angle','--use-angle=swiftshader','--enable-unsafe-swiftshader']});
    const page = await browser.newPage({viewport:{width:640,height:360}});
    try {
        // Observe the actual state passed to the renderer, after interpolation.
        await page.route('**/nautilus/main.js', async route => {
            const response = await route.fetch();
            const script = await response.text();
            await route.fulfill({response,body:script+'\nexport function renderedActors(){return state && Array.from(remoteBuffers.keys()).filter(id=>poses.has(id)).map(id=>[id,state.combat_actors.get(id)?.world_origin]);}'});
        });
        page.on('pageerror',e=>console.error(e.message));
        if(process.env.RTC_TEST_ICE){
            await page.route('**/config/webrtc.json',route=>route.fulfill({json:JSON.parse(process.env.RTC_TEST_ICE)}));
        }
        await page.goto(process.argv[3]);
        await page.locator('#address').fill('ws://127.0.0.1:'+process.env.LAN_PORT);
        await page.locator('#ticket').fill(process.env.LAN_GUEST);
        await page.locator('#character-name').fill('RTC Web');
        await page.locator('#login button').click();
        await page.waitForFunction(()=>document.querySelector('#status').textContent.includes('本星球 2 人'),{},{timeout:35000});
        const marker=process.env.RTC_TEST_DONE;
        async function waitForFile(file){
            for(let i=0;i<500;i++){
                if(fs.existsSync(file))return;
                await page.waitForTimeout(40);
            }
            throw Error('Client did not confirm '+path.extname(file));
        }
        await waitForFile(marker+'.ready');
        const origin=await page.evaluate(async()=>{
            const {renderedActors}=await import('./main.js');
            for(let i=0;i<300;i++){
                const row=renderedActors()?.find(([,p])=>p);
                if(row)return [row[0],[...row[1]]];
                await new Promise(resolve=>setTimeout(resolve,16));
            }
            throw Error('浏览器未收到队友位置');
        });
        await page.keyboard.down('KeyS');
        await waitForFile(marker+'.observed');
        await page.waitForFunction(async ([id,position])=>{
            const {renderedActors}=await import('./main.js');
            const current=renderedActors()?.find(row=>row[0]===id)?.[1];
            return current && Math.hypot(current[0]-position[0],current[2]-position[2])>.35;
        },origin,{timeout:15000});
        await page.keyboard.up('KeyS');
        fs.writeFileSync(process.env.RTC_TEST_DONE,'ok');
        console.log('Browser observed Godot movement',origin[0]);
        await page.waitForTimeout(300);
    } catch(e) {
        console.error(await page.locator('#status').textContent());
        throw e;
    } finally {await browser.close();}
})().catch(error=>{console.error(error);process.exitCode=1;});
