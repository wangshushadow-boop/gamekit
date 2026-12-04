const assert=require('node:assert/strict'),path=require('node:path'),fs=require('node:fs');
const NautilusClient=require('./nautilus-client.js');
(async()=>{
    const dir=path.resolve(process.argv[2]||'build/web/site','nautilus');
    const wasm=await require(path.join(dir,'nautilus.js'))({wasmBinary:fs.readFileSync(path.join(dir,'nautilus.wasm'))});
    assert.throws(()=>new NautilusClient(wasm,42,1n,1n,0));
    const config=fs.readFileSync(path.resolve(__dirname,'../../../games/nautilus/world.yaml'),'utf8');
    const extra=key=>Number(config.match(new RegExp('^'+key+':\\s*(\\d+)','m'))[1]);
    const rabbits=1+extra('wild_rabbits'),beasts=2+extra('wild_beasts');
    const starter=new NautilusClient(wasm,42,1n,1n,1,true);
    try{
        // 从真实嵌入式目录读取价格/丹方，验证 WASM 的 64 位整数和结构体布局。
        for(const kind of [3,4,5]){
            const option=starter.buildOption(kind);
            assert.equal(option.kind,kind);assert.ok(option.name.length);assert.ok(option.wood+option.stone>0);
            const ghost=starter.previewBuilding(kind,Math.PI/4);
            assert.equal(ghost.kind,kind);assert.ok(Math.abs(Math.hypot(...ghost.p)-1)<1e-8);
            assert.ok(Math.abs(Math.hypot(...ghost.f)-1)<1e-8);
        }
        for(const kind of [4,5]){
            const recipe=starter.homeProcess(kind);
            assert.ok(recipe.duration>0&&recipe.inputCount>0&&recipe.outputCount>0);
            assert.ok(recipe.input.length&&recipe.output.length);
        }
        const s=starter.snapshot();assert.equal(s.berries,10);assert.equal(s.shop.seeds,10);
        assert.equal(s.estate.wood,20);assert.equal(s.estate.stone,20);
        assert.equal(s.estate.benches,2);assert.equal(s.estate.cabins,2);
        assert.equal(s.animals.filter(x=>x.kind==='rabbit').length,rabbits);
        assert.equal(s.animals.filter(x=>x.kind==='beast').length,beasts);
        assert.equal(starter.inventory().items.length,19);
        assert.equal(starter.inventory().items.find(x=>x.slot===0).definition_id,'nautilus_sword');
        assert.equal(starter.inventory().items.find(x=>x.definition_id==='nautilus_tool').slot,-1);
        for(const [action,attack] of [[9,9],[17,5]]){starter.input(0,0,0,action);starter.update(20);assert.equal(starter.attributes().attack,attack);}
        assert.equal(starter.inventory().items.filter(x=>x.slot>=0).length,7);
        const hammer=starter.inventory().items.find(x=>x.definition_id==='nautilus_construction_hammer');
        assert.ok(hammer);starter.equipItem(hammer.id);assert.equal(starter.constructionToolEquipped(),true);
        const defense=starter.attributes().defense;
        starter.unequipSlot(2);assert.ok(starter.attributes().defense<defense);
        starter.equipItem(starter.inventory().items.find(x=>x.definition_id==='nautilus_helmet').id);
        assert.equal(starter.attributes().defense,defense);
        const sword=starter.inventory().items.find(x=>x.definition_id==='nautilus_sword');
        starter.equipItem(sword.id);assert.equal(starter.constructionToolEquipped(),false);assert.equal(starter.attributes().attack,8);
        assert.equal(starter.inventory().items.find(x=>x.slot===0).id,sword.id);
        const wood=starter.inventory().items.find(x=>x.definition_id==='nautilus_wood');
        starter.moveItem(wood.id,2,19);starter.renameBag(2,'材料');
        const layout=()=>starter.inventory().items.find(x=>x.definition_id==='nautilus_wood');
        assert.equal(layout().bag_index,2);assert.equal(layout().slot_index,19);
        const before=starter.saveUniverse();starter.restoreUniverse(before);assert.equal(starter.snapshot().estate.wood,20);
        assert.equal(layout().bag_index,2);assert.equal(layout().slot_index,19);assert.equal(starter.inventory().bag_names[2],'材料');
        const target=starter.planets().find(p=>p.status===0);starter.travel(target.id);assert.equal(starter.snapshot().berries,10);
        assert.equal(starter.snapshot().estate.wood,20);assert.equal(starter.inventory().items.length,19);assert.equal(layout().slot_index,19);
    }finally{starter.dispose();}
    const game=new NautilusClient(wasm,42);
    try{
        const {createSegmentQuery}=await import(require('node:url').pathToFileURL(path.resolve(dir,'../common/spatial/segment-query.mjs')).href);
        const query=createSegmentQuery(),shape=[0,0,0,1];
        assert.equal(query([-2,0,0,2,0,0],shape,1,0,0,0),1);
        assert.equal(query([-2,2,0,2,2,0],shape,1,0,0,0),0);
        assert.equal(query([0,0,0,2,0,0],shape,1,0,0,1),0);
        const {createMotionProvider}=await import(require('node:url').pathToFileURL(path.resolve(dir,'../common/spatial/surface-motion.mjs')).href);
        const provider=createMotionProvider();
        const request={p:[0,1,0],f:[0,0,-1],distance_m:.5,radius_m:30,clearance_m:.3,avoid:false,slide:false};
        const free=provider.surface(request,new Float64Array(),0);
        assert.equal(free.blocked,false);assert.ok(free.p[2]<-.01);
        const wall=new Float64Array([0,30,-.4,.3]);
        const blocked=provider.surface(request,wall,1);
        assert.equal(blocked.blocked,true);assert.ok(Math.abs(blocked.p[2])<1e-9);
        const jump=provider.vertical(0,4,9.8,.02);assert.ok(jump[0]>0&&jump[1]<4);
        assert.deepEqual(provider.vertical(.01,-3,9.8,.02),[0,0]);
        // 实际 WASM 回调：替换执行器时核心不得重复推进位置。
        const motionTest=new NautilusClient(wasm,42);
        try{
            let moves=0,jumps=0;
            const origin=motionTest.snapshot().player.p;
            assert.throws(()=>motionTest.setMotionProvider({surface:provider.surface}));
            motionTest.setMotionProvider({
                surface(q){moves++;return {p:q.p,f:q.f,blocked:true};},
                vertical(){jumps++;return [.25,0];}
            });
            motionTest.input(1,0,0);assert.equal(motionTest.update(20),1);
            assert.ok(moves>0);assert.deepEqual(motionTest.snapshot().player.p,origin);
            motionTest.input(0,0,0,4);motionTest.update(20);
            assert.ok(jumps>0);assert.equal(motionTest.snapshot().height,.25);
            const saved=motionTest.saveUniverse();motionTest.restoreUniverse(saved);
            const before=moves;motionTest.input(1,0,0);motionTest.update(20);assert.ok(moves>before);
            motionTest.setMotionProvider(provider);
            motionTest.input(1,0,0);motionTest.update(100);
            assert.notDeepEqual(motionTest.snapshot().player.p,origin);
            motionTest.setMotionProvider(null);
        }finally{motionTest.dispose();}
        let calls=0,motionCalls=0;
        game.setMotionProvider({
            surface(...args){motionCalls++;return provider.surface(...args);},
            vertical:provider.vertical
        });
        game.setSpatialQuery((...args)=>{calls++;return query(...args);});
        const scenery=game.scenery();
        assert.ok(scenery.length>100);assert.equal(scenery[0].kind,1);assert.equal(scenery[1].kind,2);
        assert.deepEqual(game.scenery(),scenery);
        let s=game.snapshot();assert.equal(s.player.hp,30);assert.equal(s.player.attack,5);
        assert.equal(s.animals.length,rabbits+beasts);assert.equal(s.bushes.length,1);
        assert.equal(game.attributes().health,30);assert.equal(game.attributes().attack,5);assert.equal(game.attributes().stamina,300);
        const template=fs.readFileSync(path.resolve(__dirname,'../../../games/nautilus/templates/character/player.yaml'),'utf8');
        const speed=Number(template.match(/^\s*movement_speed_mps:\s*([^\s#]+)/m)[1]);
        assert.equal(game.attributes().defense,0);assert.ok(Math.abs(game.attributes().movement_speed_mps-speed)<1e-5);
        const initialPack=game.inventory();
        assert.equal(initialPack.gold,20n);assert.equal(initialPack.bag_slots,30);assert.equal(initialPack.bag_count,3);
        assert.equal(initialPack.items.length,1);assert.equal(initialPack.items[0].slot,0);
        assert.equal(initialPack.items[0].definition_id,'nautilus_tool');assert.equal(initialPack.items[0].name,'工具');
        // 综合 ABI 回归：装备能力解析、占用副手、动画字段、保存恢复。
        const composed=new NautilusClient(wasm,42,8n,10n,1,true);
        try{
            const frame=()=>{const s=composed.snapshot();return s.combat_actors.get(s.player.id);};
            assert.equal(frame().primary_binding.kind,1);
            assert.equal(frame().secondary_binding.kind,2);
            assert.equal(frame().guard_gear,6);
            const sword=composed.inventory().items.find(x=>x.definition_id==='nautilus_sword').id;
            const bow=composed.inventory().items.find(x=>x.definition_id==='nautilus_bow').id;
            composed.equipItem(bow);
            assert.equal(frame().secondary_binding.kind,3);
            assert.equal(frame().guard_gear,0);
            assert.equal(frame().aim_animation,'ranged_bow_idle');
            assert.ok(!frame().equipment_visuals.includes('shield'));
            assert.ok(composed.inventory().items.some(x=>x.slot===1&&x.definition_id==='nautilus_shield'));
            composed.input(0,0,4);composed.update(20);
            assert.ok(frame().flags&16);
            composed.input(0,0,0);composed.update(20);
            composed.equipItem(sword);
            assert.equal(frame().guard_gear,6);
            composed.unequipSlot(1);
            assert.equal(frame().guard_gear,3);
            assert.equal(frame().guard_animation,'sword_block');
            composed.restoreUniverse(composed.saveUniverse());
            assert.equal(frame().guard_gear,3);
        }finally{composed.dispose();}
        const actions=new NautilusClient(wasm,42,8n,9n,1,true);
        actions.unequipSlot(1); // 主手剑自身同时提供攻击和防御
        try{
            actions.input(0,0,4);actions.update(20);
            assert.equal(actions.snapshot().stance,'guard');
            actions.input(0,0,4,3);actions.update(20);assert.equal(actions.snapshot().swing,0);
            actions.input(0,0,0);actions.update(20);assert.equal(actions.snapshot().stance,'walk');
            actions.input(0,0,0,3);actions.update(20);
            // 自动接敌期间 swing 为零，等待真正进入挥击；不修改网页表现层。
            for(let i=0;i<50&&actions.snapshot().swing<=0;i++)actions.update(20);
            assert.ok(actions.snapshot().swing>0);
            assert.throws(()=>actions.input(0,0,0,19));
            actions.input(0,0,0);
            for(let i=0;i<20&&actions.snapshot().swing>0;i++)actions.update(200);
            const origin=actions.snapshot().player.p;
            actions.input(1,1,0,18);actions.update(20);
            const first=actions.snapshot();
            assert.equal(first.stance,'dodge');assert.ok(first.dodge_phase>0&&first.dodge_phase<1);
            actions.input(0,0,0);actions.update(200);
            assert.ok(actions.snapshot().dodge_phase>first.dodge_phase);
            actions.update(200);
            const done=actions.snapshot();
            assert.equal(done.stance,'walk');assert.equal(done.dodge_phase,-1);
            assert.ok(Math.hypot(...done.player.p.map((v,i)=>v-origin[i]))>0.001);
        }finally{actions.dispose();}
        assert.equal(game.update(10),0);assert.equal(game.update(90),5);assert.ok(calls>0);assert.ok(motionCalls>0);
        assert.equal(game.update(1000),10);assert.equal(game.snapshot().tick,15n);
        game.input(0,0,0,1);game.update(20);assert.equal(game.snapshot().berries,1);
        const saved=game.saveUniverse();
        game.input(0,0,0,2);game.update(20);assert.equal(game.snapshot().bush_count,2);
        assert.throws(()=>game.restoreUniverse('schema_version: 999'));
        assert.equal(game.snapshot().bush_count,2);
        game.restoreUniverse(saved);assert.equal(game.snapshot().berries,1);assert.equal(game.snapshot().bush_count,1);
        game.input(1,0,0);for(let i=0;i<5;i++)game.update(200);
        // 星球半径为米制配置，不能以旧小星球的径向坐标阈值验收。
        assert.ok(game.snapshot().player.p[2]<0 && Math.abs(game.snapshot().player.p[2])*256>1.5);
        game.restoreUniverse(saved);
        assert.equal(game.snapshot().shop.gold,20);
        game.input(0,0,0,6);game.update(20);assert.equal(game.snapshot().shop.gold,23);assert.equal(game.snapshot().berries,0);
        game.input(0,0,0,7);game.update(20);assert.equal(game.snapshot().shop.seeds,1);assert.equal(game.snapshot().shop.gold,21);
        game.input(0,0,0,8);game.update(20);assert.equal(game.snapshot().shop.gold,6);
        const purchased=game.inventory(),steel=purchased.items.find(i=>i.definition_id==='nautilus_steel_tool');
        assert.equal(steel.slot,-1);assert.equal(purchased.items.find(i=>i.slot===0).definition_id,'nautilus_tool');
        game.input(0,0,0,9);game.update(20);assert.equal(game.snapshot().player.attack,9);
        const equipped=game.inventory();
        assert.equal(game.attributes().attack,9);assert.equal(equipped.gold,6n);
        assert.equal(equipped.items.find(i=>i.slot===0).id,steel.id);
        assert.equal(equipped.items.filter(i=>i.id===steel.id).length,1);
        assert.equal(equipped.items.find(i=>i.definition_id==='nautilus_tool').slot,-1);
        const rich=game.saveUniverse();game.restoreUniverse(rich);assert.equal(game.snapshot().shop.gold,6);assert.equal(game.snapshot().player.attack,9);
        assert.throws(()=>game.restoreUniverse('schema_version: 999'));assert.equal(game.snapshot().shop.gold,6);
        game.input(0,1,0,0);
        for(let n=0;n<300&&game.snapshot().player.f[2]<.995;n++)game.update(20);
        game.pause();assert.ok(game.snapshot().player.f[2]>.99);
        const act=action=>{game.input(0,0,0,action);game.update(20);};
        act(10);act(11);act(12);act(14);
        assert.equal(game.snapshot().estate.building_count,1);
        const estate=game.saveUniverse();assert.equal(game.snapshot().estate.stone,1);assert.equal(game.snapshot().estate.buildings[0].id,'1');
        game.restoreUniverse(estate);assert.equal(game.snapshot().estate.building_count,1);
        assert.throws(()=>game.restoreUniverse('schema_version: 999'));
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
                const saved=first.saveUniverse();assert.equal(first.snapshot().planet.seed,42);assert.equal(first.snapshot().planet.style,style);assert.equal(first.snapshot().estate.wood,1);
                second.restoreUniverse(saved);assert.equal(second.snapshot().estate.wood,1);
                assert.throws(()=>second.restoreUniverse('schema_version: 999'));
            }finally{first.dispose();second.dispose();}
        }
        const universe=new NautilusClient(wasm,42,11n,22n,1);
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
