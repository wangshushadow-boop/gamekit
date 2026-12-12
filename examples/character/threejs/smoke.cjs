// Node 中使用和浏览器相同的 C API 客户端，执行真实 WASM。
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const CharacterClient = require('../../../adapters/threejs/common/bindings/character-client.js');
(async () => {
    const site = path.resolve(process.argv[2] || 'build/web/site');
    const create = require(path.join(site,'character.js'));
    const m = await create({wasmBinary:fs.readFileSync(path.join(site,'character.wasm'))});
    assert.equal(m._demo_character_get_snapshot_stride(),80);
    for (const n of [100,1000,10000]) {
        const client = new CharacterClient(m);
        try {
            client.createScene(n);
            let a = client.read();
            assert.equal(a.byteLength,n*80);
            assert.equal(a.getBigUint64(0,true),1n);
            assert.equal(a.getFloat32(64,true),100);
            assert.equal(a.getFloat32(52,true),12);
            const last = (n-1)*80;
            assert.equal(a.getBigUint64(last,true),BigInt(n));
            assert.equal(a.getFloat32(last+64,true),75);
            assert.equal(a.getFloat32(last+52,true),15);
            assert.equal(client.health(0,-25),0);
            assert.equal(client.modifier(0,true),0);
            assert.equal(client.move(0,8,0,9,0.5),0);
            a = client.read();
            assert.equal(a.getFloat32(64,true),75);
            assert.equal(a.getFloat32(52,true),20);
            assert.equal(a.getFloat32(8,true),8);
            assert.equal(a.getFloat32(16,true),9);
            assert.equal(a.getFloat32(20,true),0.5);
            assert.equal(client.modifier(0,false),0);
            assert.equal(client.read().getFloat32(52,true),12);
            assert.equal(client.health(0,-1000),0);
            a = client.read();
            assert.equal(a.getFloat32(64,true),0);
            assert.equal(a.getUint32(72,true),0);
            assert.notEqual(client.health(0,25),0);
            assert.equal(m._character_destroy(client.context,client.id(1)),0);
            assert.equal(client.read().getInt32(80+76,true),1);
            assert.equal(m._character_get_count(client.context),BigInt(n-1));
            console.log('C API WASM smoke passed:',n);
        } finally { client.dispose(); }
    }
})().catch(e => {console.error(e); process.exitCode=1;});
