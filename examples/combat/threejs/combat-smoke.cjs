const assert=require('node:assert/strict'),fs=require('node:fs'),path=require('node:path');
const CombatClient=require('../../../adapters/threejs/common/bindings/combat-client.js');
(async()=>{
    const site=path.resolve(process.argv[2]||'build/web/site');
    const w=await require(path.join(site,'combat.js'))({wasmBinary:fs.readFileSync(path.join(site,'combat.wasm'))});
    const c=new CombatClient(w),r=c.load('/combat/example.yaml','melee_basic');
    const input={hit:{mode:0,distance_m:1.5,angle_deg:30,hit_roll:.5},damage:{attack:20,critical_roll:.5},
        defense:{defense:5,resistance:0,block_rate:0,block_damage_multiplier:.5,block_roll:.5}};
    assert.equal(c.resolve(r,input).final_damage,15);
    assert.equal(c.resolve(r,{...input,hit:{...input.hit,distance_m:2}}).hit,false);
    assert.equal(c.resolve(r,{...input,hit:{...input.hit,mode:1,external_hit:1,distance_m:100}}).final_damage,15);
    for(const n of [100,1000,10000]){
        const rows=c.resolveBatch(r,Array.from({length:n},(_,i)=>i%2?{...input,hit:{...input.hit,distance_m:3}}:input));
        assert.equal(rows.length,n);assert.equal(rows.filter(x=>x.hit).length,n/2);assert.ok(rows.every(x=>x.error===0&&x.final_damage===(x.hit?15:0)));
        console.log('Combat WASM batch passed:',n);
    }
    const bad=c.resolveBatch(r,[{...input,damage:{attack:-1,critical_roll:.5}},input]);
    assert.equal(bad[0].error,1);assert.equal(bad[1].final_damage,15);
    assert.deepEqual(c.effect(10,100,-15),{new_value:0,applied_delta:-10,depleted:true});
    const q={shape:1,origin_x:0,origin_z:0,forward_x:0,forward_z:1,radius_m:2,half_angle_deg:90};
    assert.deepEqual(c.query(q,[{id:1n,x:0,z:1},{id:2n,x:0,z:-1},{id:3n,x:0,z:3}]),[true,false,false]);
    const ratio=c.load('/combat/armor_ratio.yaml','armor_ratio');
    assert.equal(c.resolve(ratio,{...input,defense:{...input.defense,defense:100}}).final_damage,10);
    console.log('Combat standalone WASM smoke passed');
})().catch(e=>{console.error(e);process.exitCode=1;});
