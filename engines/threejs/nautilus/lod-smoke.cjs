const assert=require('node:assert/strict'),fs=require('node:fs'),path=require('node:path');
(async()=>{
    const {parseCameraConfig,planetLOD,projectedDiameterPx,viewLOD,dampDistance,relativePosition,fitDistance}=await import('./planet-lod.mjs');
    const config=parseCameraConfig(fs.readFileSync(path.join(__dirname,'config/camera.yaml'),'utf8'));
    const radius=30,focal=700;
    const samples=[100,1000,3000,10000,100000].map(depth=>planetLOD(projectedDiameterPx(radius,depth,focal),config));
    assert.equal(samples[0].sphere,1);assert.equal(samples.at(-1).point,1);
    assert.equal(samples.at(-1).pointPx,config.universe.point_min_px);
    for(let i=0;i<samples.length;i++){
        assert.ok(Math.abs(samples[i].sphere+samples[i].point-1)<1e-12);
        if(i){assert.ok(samples[i].sphere<=samples[i-1].sphere);assert.ok(samples[i].pointPx<=samples[i-1].pointPx);}
    }
    const blend=planetLOD(9,config);assert.ok(blend.sphere>0&&blend.sphere<1);
    assert.deepEqual(relativePosition({x:1250,y:-40,z:7},{x:250,y:60,z:-3},5),[5000,-500,50]);
    assert.equal(viewLOD(10,config).surface,1);assert.equal(viewLOD(10,config).space,0);
    assert.equal(viewLOD(500,config).surface,0);assert.equal(viewLOD(500,config).space,1);
    assert.ok(viewLOD(90,config).focus>0&&viewLOD(90,config).focus<1);
    let distance=10;
    for(let i=0;i<60;i++){const next=dampDistance(distance,2000,1/60,9);assert.ok(next>=distance&&next<=2000);distance=next;}
    assert.ok(distance>1990);
    assert.ok(fitDistance(1000,49,.5,1.18)>fitDistance(1000,49,2,1.18));
    assert.throws(()=>parseCameraConfig('{}'));
    console.log('Nautilus projection LOD, relative coordinates and continuous zoom passed');
})().catch(e=>{console.error(e);process.exitCode=1;});
