const assert=require('node:assert/strict');
const fs=require('node:fs'),path=require('node:path');
const InventoryClient=require('../../../adapters/threejs/common/bindings/inventory-client.js');
(async()=>{
    const site=path.resolve(process.argv[2]||'build/web/site');
    const m=await require(path.join(site,'inventory.js'))({wasmBinary:fs.readFileSync(path.join(site,'inventory.wasm'))});
    const c=new InventoryClient(m);
    try{
        c.load('/templates/example.yaml');c.load('/templates/bread.yaml');
        const a=c.create(6,10000),b=c.create(6,2000);
        assert.equal(c.add(a,'bread',25),0);
        let s=c.snapshot(a);assert.equal(s.weight_g,5000n);assert.equal(s.items.length,2);assert.equal(s.items[0].quantity,20);
        const id=s.items[0].id;
        assert.equal(c.move(a,id,a,4),0);assert.equal(c.snapshot(a).items[0].slot_index,4);
        assert.equal(c.transfer(a,b,id,11),8);assert.equal(c.snapshot(a).weight_g,5000n);
        assert.equal(c.split(a,id,4),0);s=c.snapshot(a);
        assert.equal(c.merge(a,s.items[2].id,s.items[1].id),0);
        assert.equal(c.transfer(a,b,id,5),0);assert.equal(c.snapshot(b).weight_g,1000n);
        assert.equal(c.remove(b,c.snapshot(b).items[0].id,5),0);assert.equal(c.snapshot(b).used_slots,0);
        assert.equal(c.add(a,'iron_sword',1),0);
        console.log('Inventory WASM smoke passed');
    }finally{c.dispose();}
})().catch(e=>{console.error(e);process.exitCode=1;});
