const assert=require('node:assert/strict'),path=require('node:path'),fs=require('node:fs');
const NautilusClient=require('./adapters/threejs/nautilus-client.js');
(async()=>{
    const dir=path.resolve(process.argv[2]||'build/web/site','nautilus');
    const wasm=await require(path.join(dir,'nautilus.js'))({wasmBinary:fs.readFileSync(path.join(dir,'nautilus.wasm'))});
    const game=new NautilusClient(wasm,42);
    try{
        let s=game.snapshot();assert.equal(s.player.hp,30);assert.equal(s.player.attack,5);
        assert.equal(s.animals.length,3);assert.equal(s.bushes.length,1);
        assert.equal(game.update(10),0);assert.equal(game.update(90),5);
        assert.equal(game.update(1000),10);assert.equal(game.snapshot().tick,15n);
        game.input(0,0,0,1);game.update(20);assert.equal(game.snapshot().berries,1);
        const saved=game.save();assert.equal(saved.version,2);assert.equal(saved.berries,1);
        game.input(0,0,0,2);game.update(20);assert.equal(game.snapshot().bush_count,2);
        assert.throws(()=>game.restore({...saved,player:{...saved.player,hp:0}}));
        assert.equal(game.snapshot().bush_count,2);
        game.restore(saved);assert.equal(game.snapshot().berries,1);assert.equal(game.snapshot().bush_count,1);
        game.input(1,0,0);for(let i=0;i<5;i++)game.update(200);
        assert.ok(game.snapshot().player.p[2]<-.05);
        game.restore(saved);
        assert.equal(game.snapshot().shop.gold,20);
        game.input(0,0,0,6);game.update(20);assert.equal(game.snapshot().shop.gold,23);assert.equal(game.snapshot().berries,0);
        game.input(0,0,0,7);game.update(20);assert.equal(game.snapshot().shop.seeds,1);assert.equal(game.snapshot().shop.gold,21);
        game.input(0,0,0,8);game.update(20);assert.equal(game.snapshot().shop.gold,6);
        game.input(0,0,0,9);game.update(20);assert.equal(game.snapshot().player.attack,9);
        const rich=game.save();game.restore(rich);assert.equal(game.snapshot().shop.gold,6);assert.equal(game.snapshot().player.attack,9);
        assert.throws(()=>game.restore({...rich,gold:999999}));
        assert.equal(game.snapshot().shop.gold,6);
        game.restore({...saved,version:1});assert.equal(game.snapshot().shop.gold,20);assert.equal(game.snapshot().player.attack,5);
        console.log('Nautilus C++ WASM smoke passed');
    }finally{game.dispose();}
})().catch(e=>{console.error(e);process.exitCode=1;});
