const assert=require('node:assert/strict'),path=require('node:path'),fs=require('node:fs');
const NautilusClient=require('./nautilus-client.js');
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
        const saved=game.save();assert.equal(saved.version,4);assert.equal(saved.berries,1);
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
        const legacy=game.save();
        game.restore({...legacy,version:2});assert.equal(game.snapshot().estate.wood,0);
        const home=game.save();home.player.f=[0,0,1];game.restore(home);
        const act=action=>{game.input(0,0,0,action);game.update(20);};
        act(10);act(11);act(12);act(14);
        assert.equal(game.snapshot().estate.building_count,1);
        const estate=game.save();assert.equal(estate.stone,1);assert.equal(estate.buildings[0].id,'1');
        game.restore(estate);assert.equal(game.snapshot().estate.building_count,1);
        assert.throws(()=>game.restore({...estate,planet_id:'2'}));
        assert.equal(game.snapshot().estate.building_count,1);
        const other=new NautilusClient(wasm,42,9n,17n);
        try{assert.equal(other.snapshot().estate.planet_id,'17');assert.equal(other.snapshot().estate.building_count,0);}
        finally{other.dispose();}
        for(let style=1;style<=4;style++){
            const first=new NautilusClient(wasm,42,1n,BigInt(style)+100n,style),second=new NautilusClient(wasm,42,1n,BigInt(style)+100n,style);
            try{
                const a=first.terrain(),b=second.terrain();
                assert.deepEqual(a.heights,b.heights);assert.deepEqual(a.surfaces,b.surfaces);
                assert.ok(a.surfaces.includes(2));assert.equal(first.snapshot().estate.resources.length,16);
                first.input(0,0,0,10);first.update(20);
                const saved=first.save();assert.equal(saved.seed,42);assert.equal(saved.style,style);assert.equal(saved.wood,1);
                second.restore(saved);assert.equal(second.snapshot().estate.wood,1);
                assert.throws(()=>second.restore({...saved,seed:43}));
            }finally{first.dispose();second.dispose();}
        }
        const universe=new NautilusClient(wasm,42,11n,22n,1,true);
        try{
            const rows=universe.planets(),target=rows.find(p=>p.status===0&&p.style===2),publicPlanet=rows.find(p=>p.status===3);
            assert.ok(target&&publicPlanet&&rows.length>100);
            assert.equal(universe.universe().home_planet_id,22n);
            const weather=universe.weather(target.id);
            universe.update(200);assert.notEqual(universe.weather(target.id).day_fraction,weather.day_fraction);
            universe.input(0,0,0,1);universe.update(20);
            const player=universe.snapshot(),gold=player.shop.gold;
            assert.throws(()=>universe.travel(publicPlanet.id,1));assert.equal(universe.universe().home_planet_id,22n);
            universe.travel(target.id,0);assert.equal(universe.universe().current_planet_id,target.id);
            assert.equal(universe.snapshot().berries,player.berries);assert.equal(universe.snapshot().shop.gold,gold);
            universe.travel(target.id,1);assert.equal(universe.universe().home_planet_id,target.id);
            assert.equal(universe.planets().find(p=>p.id===22n).status,2);
            universe.travel(target.id,2);assert.equal(universe.universe().home_planet_id,0n);
            const text=universe.saveUniverse();
            assert.throws(()=>universe.restoreUniverse('schema_version: 999'));
            assert.equal(universe.universe().current_planet_id,target.id);
            universe.restoreUniverse(text);assert.equal(universe.universe().home_planet_id,0n);
            universe.travel(22n,1);assert.equal(universe.universe().home_planet_id,22n);
            assert.equal(universe.snapshot().shop.gold,gold);
        }finally{universe.dispose();}
        console.log('Nautilus C++ WASM smoke passed');
    }finally{game.dispose();}
})().catch(e=>{console.error(e);process.exitCode=1;});
