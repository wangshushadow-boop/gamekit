// Node 中执行真实 WASM，验证 JS -> C++ -> JS，不依赖 WebGL。
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
(async () => {
    const site = path.resolve(process.argv[2] || 'build/web/site');
    const create = require(path.join(site,'character.js'));
    const m = await create({wasmBinary:fs.readFileSync(path.join(site,'character.wasm'))});
    assert.equal(m._demo_stride(),11);
    const read = () => {
        const pointer = m._demo_read();
        assert.ok(pointer);
        return m.HEAPF32.slice(pointer/4,pointer/4 + m._demo_count()*11);
    };
    for (const n of [100,1000,10000]) {
        assert.equal(m._demo_reset(n),n);
        assert.equal(m._demo_count(),n);
        let a = read();
        assert.equal(a.length,n*11);
        assert.equal(a[0],1); assert.equal(a[6],100); assert.equal(a[9],12);
        const last = (n-1)*11;
        assert.equal(a[last],n); assert.equal(a[last+1],1);
        assert.equal(a[last+6],75); assert.equal(a[last+9],15);
        assert.equal(m._demo_health(0,-25),0);
        assert.equal(m._demo_modifier(0,1),0);
        assert.equal(m._demo_move(0,8,9),0);
        a = read();
        assert.equal(a[6],75); assert.equal(a[9],20);
        assert.equal(a[2],8); assert.equal(a[4],9);
        assert.equal(m._demo_modifier(0,0),0); assert.equal(read()[9],12);
        assert.equal(m._demo_health(0,-1000),0);
        a = read(); assert.equal(a[6],0); assert.equal(a[10],0);
        assert.notEqual(m._demo_health(0,25),0);
        assert.notEqual(m._demo_reset(10001),10001);
        assert.equal(m._demo_count(),n);
        console.log('WASM smoke passed:',n);
    }
})().catch(e => {console.error(e); process.exitCode=1;});
