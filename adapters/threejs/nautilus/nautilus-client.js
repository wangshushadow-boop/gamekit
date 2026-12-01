// JS 仅完成 WASM ABI 数据编解码；所有业务规则在 C++ 中执行。
(function(root){
    const messages=['前方的红果熟了，靠近后按 E 采摘。','绒耳兔吃掉了浆果，向你靠近了一点。','附近没有成熟的浆果。','背包已满。',
        '采到一颗浆果。靠近兔子喂食，或换个地方种下。','先获得浆果或种子。','离其他果丛再远一点。','已种下浆果，稍后会结果。',
        '你在家门口醒来了。','小动物回窝休养了。','挡住了正面冲撞，受到的伤害降低。','被冲撞了！转向侧面避开下一击。',
        '绒耳兔受惊跑开了。','壳角兽开始刨地，快躲开！','举起工具……','挥了一下，目标不在前方近处。','果园已满。','请靠近家园商店。','交易成功。','交易失败：余额、库存或容量不足。','已拥有钢制工具。','已穿戴钢制工具。','附近没有可采集的资源。','采集成功。','制作完成，可以摆放。','材料或成品不足。','这里不能摆放，请转向或换个位置。','建造完成。','已收回背包。','附近没有可收回的建筑。','建筑数量已达上限。','只有星球所有者可以种植、建造或拆除。'];
    const kinds=['player','rabbit','beast'],modes=['idle','windup','charge','recover','stunned','flee','rest'],stances=['walk','sprint','crouch','guard'];
    const check=e=>{if(e!==0)throw new Error('Nautilus API 错误码 '+e);};
    const vector=(v,o)=>[v.getFloat64(o,true),v.getFloat64(o+8,true),v.getFloat64(o+16,true)];
    const writeVector=(v,o,p)=>p.forEach((x,k)=>v.setFloat64(o+k*8,x,true));
    class NautilusClient{
        constructor(wasm,seed=1,playerId=1n,planetId=1n,style=0,universe=false){
            this.isUniverse=universe;
            this.wasm=wasm;
            const bytes=new TextEncoder().encode('/nautilus\0');
            this.context=this.buffer(bytes.length,p=>this.buffer(4,out=>{
                wasm.HEAPU8.set(bytes,p);check((universe?wasm._nautilus_create_universe:wasm._nautilus_create_planet)(p,seed,playerId,planetId,style,out));return this.view(out,4).getUint32(0,true);
            }));
        }
        buffer(size,fn){
            const p=this.wasm._malloc(Math.max(size,1));
            if(!p)throw Error('WASM 内存不足');
            try{return fn(p);}finally{this.wasm._free(p);}
        }
        view(p,n){return new DataView(this.wasm.HEAPU8.buffer,p,n);}
        input(walk,steer,flags,action=0){check(this.wasm._nautilus_submit_input(this.context,walk,steer,flags,action));}
        update(ms){return this.buffer(4,p=>{check(this.wasm._nautilus_update(this.context,ms,p));return this.view(p,4).getUint32(0,true);});}
        pause(){check(this.wasm._nautilus_pause(this.context));}
        readBushes(p,count){
            const v=this.view(p,count*32);
            return Array.from({length:count},(_,i)=>({p:vector(v,i*32),ready:v.getFloat64(i*32+24,true)}));
        }
        snapshot(){
            return this.buffer(432,p=>{
                check(this.wasm._nautilus_get_snapshot(this.context,p));
                const v=this.view(p,432),actors=Array.from({length:4},(_,i)=>{
                    const o=i*80;return {p:vector(v,o),f:vector(v,o+24),id:v.getBigUint64(o+48,true),
                        hp:v.getFloat32(o+56,true),max_health:v.getFloat32(o+60,true),attack:v.getFloat32(o+64,true),
                        kind:kinds[v.getUint32(o+68,true)],mode:modes[v.getUint32(o+72,true)]};
                });
                const count=v.getUint32(428,true),result={player:actors[0],animals:actors.slice(1),rock:vector(v,320),home:vector(v,344),
                    radius:v.getFloat64(368,true),height:v.getFloat64(376,true),swing:v.getFloat64(384,true),swing_duration:v.getFloat64(392,true),
                    tick:v.getBigUint64(400,true),friendship:Number(v.getBigUint64(408,true)),berries:v.getUint32(416,true),
                    stance:stances[v.getUint32(420,true)],message:messages[v.getUint32(424,true)],bush_count:count};
                result.bushes=this.buffer(count*32,b=>{check(this.wasm._nautilus_get_bushes(this.context,b,count));return this.readBushes(b,count);});
                result.shop=this.shop();result.planet=this.planet();result.estate=this.estate(result.planet.resource_count);
                if(this.isUniverse){result.universe=this.universe();result.climate=this.weather(result.universe.current_planet_id);}return result;
            });
        }
        shop(){
            return this.buffer(80,p=>{
                check(this.wasm._nautilus_get_shop(this.context,p));const v=this.view(p,80);
                const out={};
                ['gold','merchant_gold','berry_buy_price','berry_sell_price','seed_price','tool_price'].forEach((k,i)=>out[k]=Number(v.getBigUint64(i*8,true)));
                ['seeds','merchant_berries','merchant_seeds','tool_owned','tool_equipped','merchant_tool_stock','shop_near'].forEach((k,i)=>out[k]=v.getUint32(48+i*4,true));
                return out;
            });
        }
        readBuildings(p,count){
            const v=this.view(p,count*64);
            return Array.from({length:count},(_,i)=>{
                const o=i*64;return {p:vector(v,o),f:vector(v,o+24),id:String(v.getBigUint64(o+48,true)),kind:v.getUint32(o+56,true)};
            });
        }
        planet(){
            return this.buffer(40,p=>{
                check(this.wasm._nautilus_get_planet(this.context,p));const v=this.view(p,40),out={};
                ['style','seed','generator_version','resource_count','weather','collection_mask','width','height'].forEach((k,i)=>out[k]=v.getUint32(i*4,true));
                out.weather_time_s=v.getFloat64(32,true);return out;
            });
        }
        terrain(){
            const {width,height}=this.planet(),count=width*height;
            // 地形为不可变数据，仅在创建场景时读取一次。
            return this.buffer(count*8,p=>{
                check(this.wasm._nautilus_get_terrain(this.context,p,count));const v=this.view(p,count*8);
                const heights=new Float32Array(count),surfaces=new Uint8Array(count);
                for(let i=0;i<count;i++){heights[i]=v.getFloat32(i*8,true);surfaces[i]=v.getUint32(i*8+4,true);}
                return {width,height,heights,surfaces};
            });
        }
        estate(resourceCount){
            return this.buffer(216,p=>{
                check(this.wasm._nautilus_get_home(this.context,p));const v=this.view(p,216);
                const out={player_id:String(v.getBigUint64(0,true)),planet_id:String(v.getBigUint64(8,true)),day_fraction:v.getFloat64(16,true)};
                ['wood','stone','benches','cabins','building_count','bench_wood','cabin_wood','cabin_stone'].forEach((k,i)=>out[k]=v.getUint32(24+i*4,true));
                out.resources=this.buffer(resourceCount*40,rows=>{
                    check(this.wasm._nautilus_get_resources(this.context,rows,resourceCount));const data=this.view(rows,resourceCount*40);
                    return Array.from({length:resourceCount},(_,i)=>{const o=i*40;return {p:vector(data,o),ready:data.getFloat64(o+24,true),kind:data.getUint32(o+32,true)};});
                });
                out.buildings=this.buffer(out.building_count*64,b=>{check(this.wasm._nautilus_get_buildings(this.context,b,out.building_count));return this.readBuildings(b,out.building_count);});
                return out;
            });
        }
        save(){
            const state=this.snapshot(),count=state.bush_count,n=state.estate.building_count;
            return this.buffer(336,p=>this.buffer(count*32,b=>this.buffer(n*64,buildings=>{
                check(this.wasm._nautilus_save_v4(this.context,p,b,count,buildings,n));
                const v=this.view(p,336);
                return {version:v.getUint32(64,true),player:{p:vector(v,0),f:vector(v,24),hp:v.getFloat64(48,true)},
                    berries:v.getUint32(68,true),friendship:Number(v.getBigUint64(56,true)),bushes:this.readBushes(b,count),
                    gold:Number(v.getBigUint64(80,true)),merchant_gold:Number(v.getBigUint64(88,true)),seeds:v.getUint32(96,true),merchant_berries:v.getUint32(100,true),merchant_seeds:v.getUint32(104,true),tool_owned:v.getUint32(108,true),tool_equipped:v.getUint32(112,true),
                    player_id:String(v.getBigUint64(120,true)),planet_id:String(v.getBigUint64(128,true)),day_fraction:v.getFloat64(136,true),
                    wood:v.getUint32(144,true),stone:v.getUint32(148,true),benches:v.getUint32(152,true),cabins:v.getUint32(156,true),
                    resource_ready:Array.from({length:4},(_,i)=>v.getFloat64(168+i*8,true)),next_building_id:String(v.getBigUint64(200,true)),buildings:this.readBuildings(buildings,n),
                    style:v.getUint32(208,true),seed:v.getUint32(212,true),generator_version:v.getUint32(216,true),collection_mask:v.getUint32(220,true),
                    resource_count:v.getUint32(224,true),weather_time_s:v.getFloat64(232,true),extra_resource_ready:Array.from({length:12},(_,i)=>v.getFloat64(240+i*8,true))};
            })));
        }
        restore(s){
            // 只检查编码类型和整数范围，避免 JS 向固定宽度 ABI 转换时截断；游戏校验由 C++ 完成。
            const vec=p=>Array.isArray(p)&&p.length===3&&p.every(x=>typeof x==='number');
            if(!s||![1,2,3,4].includes(s.version)||!vec(s.player?.p)||!vec(s.player?.f)||typeof s.player.hp!=='number'||
                !Number.isSafeInteger(s.friendship)||s.friendship<0||!Number.isInteger(s.berries)||s.berries<0||s.berries>0xffffffff||
                !Array.isArray(s.bushes)||!s.bushes.length||s.bushes.length>4096||
                !s.bushes.every(b=>vec(b?.p)&&typeof b.ready==='number'))throw Error('存档格式无效');
            if(s.version>=2&&(!['gold','merchant_gold'].every(k=>Number.isSafeInteger(s[k])&&s[k]>=0)||
                !['seeds','merchant_berries','merchant_seeds','tool_owned','tool_equipped'].every(k=>Number.isInteger(s[k])&&s[k]>=0&&s[k]<=0xffffffff)))
                throw Error('经济存档格式无效');
            const id=x=>typeof x==='string'&&/^[1-9][0-9]{0,19}$/.test(x)&&BigInt(x)<=0xffffffffffffffffn;
            if(s.version>=3&&(!id(s.player_id)||!id(s.planet_id)||!id(s.next_building_id)||typeof s.day_fraction!=='number'||
                !['wood','stone','benches','cabins'].every(k=>Number.isInteger(s[k])&&s[k]>=0&&s[k]<=0xffffffff)||
                !Array.isArray(s.resource_ready)||s.resource_ready.length!==4||!s.resource_ready.every(n=>typeof n==='number')||
                !Array.isArray(s.buildings)||s.buildings.length>128||
                !s.buildings.every(b=>b&&id(b.id)&&vec(b.p)&&vec(b.f)&&[1,2].includes(b.kind))))throw Error('家园存档格式无效');
            if(s.version===4&&(!['style','seed','generator_version','collection_mask','resource_count'].every(k=>Number.isInteger(s[k])&&s[k]>=0&&s[k]<=0xffffffff)||
                typeof s.weather_time_s!=='number'||!Array.isArray(s.extra_resource_ready)||s.extra_resource_ready.length!==12||
                !s.extra_resource_ready.every(n=>typeof n==='number')))throw Error('星球存档格式无效');
            const size=s.version===4?336:s.version===3?208:s.version===2?120:80;
            this.buffer(size,p=>this.buffer(s.bushes.length*32,b=>{
                const v=this.view(p,size);writeVector(v,0,s.player.p);writeVector(v,24,s.player.f);
                v.setFloat64(48,s.player.hp,true);v.setBigUint64(56,BigInt(s.friendship),true);
                [s.version,s.berries,s.bushes.length,0].forEach((n,i)=>v.setUint32(64+i*4,n,true));
                const rows=this.view(b,s.bushes.length*32);
                s.bushes.forEach((item,i)=>{writeVector(rows,i*32,item.p);rows.setFloat64(i*32+24,item.ready,true);});
                if(s.version>=2){
                    v.setBigUint64(80,BigInt(s.gold),true);v.setBigUint64(88,BigInt(s.merchant_gold),true);
                    [s.seeds,s.merchant_berries,s.merchant_seeds,s.tool_owned,s.tool_equipped,0].forEach((n,i)=>v.setUint32(96+i*4,n,true));
                    if(s.version>=3){
                        v.setBigUint64(120,BigInt(s.player_id),true);v.setBigUint64(128,BigInt(s.planet_id),true);v.setFloat64(136,s.day_fraction,true);
                        [s.wood,s.stone,s.benches,s.cabins,s.buildings.length,0].forEach((n,i)=>v.setUint32(144+i*4,n,true));
                        s.resource_ready.forEach((n,i)=>v.setFloat64(168+i*8,n,true));v.setBigUint64(200,BigInt(s.next_building_id),true);
                        this.buffer(s.buildings.length*64,buildings=>{
                            const rows=this.view(buildings,s.buildings.length*64);
                            s.buildings.forEach((item,i)=>{const o=i*64;writeVector(rows,o,item.p);writeVector(rows,o+24,item.f);
                                rows.setBigUint64(o+48,BigInt(item.id),true);rows.setUint32(o+56,item.kind,true);rows.setUint32(o+60,0,true);});
                            if(s.version===4){
                                // malloc 可能扩展 WASM 内存，重新获取视图。
                                const header=this.view(p,size);
                                [s.style,s.seed,s.generator_version,s.collection_mask,s.resource_count,0].forEach((n,i)=>header.setUint32(208+i*4,n,true));
                                header.setFloat64(232,s.weather_time_s,true);s.extra_resource_ready.forEach((n,i)=>header.setFloat64(240+i*8,n,true));
                                check(this.wasm._nautilus_restore_v4(this.context,p,b,s.bushes.length,buildings,s.buildings.length));
                            }else check(this.wasm._nautilus_restore_v3(this.context,p,b,s.bushes.length,buildings,s.buildings.length));
                        });
                    }else check(this.wasm._nautilus_restore_v2(this.context,p,b,s.bushes.length));
                }else check(this.wasm._nautilus_restore(this.context,p,b,s.bushes.length));
            }));
        }
        universe(){
            return this.buffer(40,p=>{
                check(this.wasm._nautilus_get_universe(this.context,p));const v=this.view(p,40);
                return {player_id:v.getBigUint64(0,true),home_planet_id:v.getBigUint64(8,true),current_planet_id:v.getBigUint64(16,true),tick:v.getBigUint64(24,true),planet_count:v.getUint32(32,true)};
            });
        }
        planets(){
            const count=this.universe().planet_count;
            return this.buffer(count*56,p=>{
                check(this.wasm._nautilus_get_planets(this.context,p,count));const v=this.view(p,count*56);
                return Array.from({length:count},(_,i)=>{const o=i*56;return {id:v.getBigUint64(o,true),owner_id:v.getBigUint64(o+8,true),
                    x:Number(v.getBigInt64(o+16,true)),y:Number(v.getBigInt64(o+24,true)),z:Number(v.getBigInt64(o+32,true)),
                    style:v.getUint32(o+40,true),seed:v.getUint32(o+44,true),status:v.getUint32(o+48,true)};});
            });
        }
        weather(id){
            return this.buffer(48,p=>{
                check(this.wasm._nautilus_get_weather(this.context,BigInt(id),p));const v=this.view(p,48);
                return {temperature_c:v.getFloat64(0,true),wind_mps:v.getFloat64(8,true),humidity:v.getFloat64(16,true),
                    remaining_s:v.getFloat64(24,true),day_fraction:v.getFloat64(32,true),type:v.getUint32(40,true)};
            });
        }
        travel(id,action=0){check(this.wasm._nautilus_travel(this.context,BigInt(id),action));}
        saveUniverse(){
            return this.buffer(4,written=>{
                check(this.wasm._nautilus_save_universe(this.context,0,0,written));
                const size=this.view(written,4).getUint32(0,true);
                return this.buffer(size,p=>{check(this.wasm._nautilus_save_universe(this.context,p,size,written));
                    return new TextDecoder().decode(this.wasm.HEAPU8.subarray(p,p+size));});
            });
        }
        restoreUniverse(text){
            const bytes=new TextEncoder().encode(text);
            this.buffer(bytes.length,p=>{this.wasm.HEAPU8.set(bytes,p);check(this.wasm._nautilus_restore_universe(this.context,p,bytes.length));});
        }
        dispose(){if(this.context)this.wasm._nautilus_destroy(this.context);this.context=0;}
    }
    root.NautilusClient=NautilusClient;
    if(typeof module!=='undefined'&&module.exports)module.exports=NautilusClient;
})(globalThis);
