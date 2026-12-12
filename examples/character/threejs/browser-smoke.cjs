// 实际在浏览器中加载 WASM 和 Three.js，验证页面交互。
const assert = require('node:assert/strict');
const path = require('node:path');
const {chromium} = require(path.resolve(process.argv[2], 'node_modules/playwright'));
(async () => {
    const browser = await chromium.launch({args:['--use-gl=angle','--use-angle=swiftshader','--enable-unsafe-swiftshader']});
    try {
        const page = await browser.newPage({viewport:{width:1280,height:900}});
        const errors = [];
        page.on('pageerror', e => errors.push(e.message));
        // 服务器刚启动时允许短暂重试。
        for (let attempt = 0; ; attempt++) {
            try { await page.goto('http://127.0.0.1:8080/'); break; }
            catch (e) { if (attempt === 9) throw e; await new Promise(r=>setTimeout(r,300)); }
        }
        await page.locator('#controls:not([disabled])').waitFor({timeout:30000});
        assert.equal(await page.locator('#total').textContent(),'100');
        await page.locator('#move').click();
        assert.match(await page.locator('#details').textContent(), /-5\.8 \/ -6\.8/);
        await page.locator('#damage').click();
        assert.match(await page.locator('#details').textContent(), /75 \/ 100/);
        await page.locator('#buff').click();
        assert.match(await page.locator('#details').textContent(), /攻击20/);
        for (const n of ['1000','10000']) {
            await page.locator('#count').selectOption(n);
            await page.locator('#reset').click();
            assert.equal(await page.locator('#total').textContent(),n);
            assert.equal(await page.locator('#alive').textContent(),n);
        }
        await page.locator('#bench').click();
        assert.match(await page.locator('#bench_ms').textContent(), /ms/);
        assert.equal(await page.locator('#scene canvas').count(),1);
        assert.deepEqual(errors,[]);
        console.log('Browser smoke passed: 100 / 1000 / 10000');
    } finally { await browser.close(); }
})().catch(e=>{console.error(e); process.exitCode=1;});
