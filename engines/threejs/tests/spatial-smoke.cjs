const assert=require('node:assert/strict'),fs=require('node:fs'),path=require('node:path');
(async()=>{
    const site=path.resolve(process.argv[2]||'build/web/site');
    const SpatialClient=require(path.join(site,'spatial-client.js'));
    const wasm=await require(path.join(site,'spatial.js'))({wasmBinary:fs.readFileSync(path.join(site,'spatial.wasm'))});
    const client=new SpatialClient(wasm);
    const q={shape:1,origin_x:0,origin_z:0,forward_x:0,forward_z:1,radius_m:2,half_angle_deg:90};
    const candidates=[{id:1n,x:0,z:1},{id:2n,x:0,z:-1},{id:3n,x:0,z:3}];
    assert.deepEqual(client.query(q,candidates),[true,false,false]);
    assert.deepEqual(client.query({...q,shape:0},candidates),[true,true,false]);
    assert.deepEqual(client.query(q,[]),[]);
    assert.throws(()=>client.query({...q,forward_z:0},candidates));
    console.log('Spatial standalone WASM smoke passed');
})().catch(e=>{console.error(e);process.exitCode=1;});
