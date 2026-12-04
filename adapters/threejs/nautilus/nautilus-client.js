// JS 仅完成 WASM ABI 数据编解码；所有业务规则在 C++ 中执行。
(function(root){
    const messages=['前方的红果熟了，靠近后按 E 采摘。','绒耳兔吃掉了浆果，向你靠近了一点。','附近没有成熟的浆果。','背包已满。',
        '采到一颗浆果。靠近兔子喂食，或换个地方种下。','先获得浆果或种子。','离其他果丛再远一点。','已种下浆果，稍后会结果。',
        '你在家门口醒来了。','小动物回窝休养了。','挡住了正面冲撞，受到的伤害降低。','被冲撞了！转向侧面避开下一击。',
        '绒耳兔受惊跑开了。','壳角兽开始刨地，快躲开！','举起工具……','挥了一下，目标不在前方近处。','果园已满。','请靠近家园商店。','交易成功。','交易失败：余额、库存或容量不足。','已拥有钢制工具。','已穿戴装备。','附近没有可采集的资源。','采集成功。','制作完成，可以摆放。','材料或成品不足。','这里不能摆放，请转向或换个位置。','建造完成。','已收回背包。','附近没有可收回的建筑。','建筑数量已达上限。','只有星球所有者可以种植、建造或拆除。','设施中还有物品或任务，请先收取。'];
    const kinds=['player','rabbit','beast'],modes=['idle','windup','charge','recover','stunned','flee','rest','chase','return'],stances=['walk','sprint','crouch','guard','dodge','step_dodge'];
    const check=e=>{if(e!==0)throw new Error('Nautilus API 错误码 '+e);};
    const vector=(v,o)=>[v.getFloat64(o,true),v.getFloat64(o+8,true),v.getFloat64(o+16,true)];
    class NautilusClient{
        constructor(wasm,seed=1,playerId=1n,planetId=1n,style=1,starterKit=false,dataRoot="/nautilus"){
            this.wasm=wasm;
            const bytes=new TextEncoder().encode(dataRoot+'\0');
            this.context=this.buffer(bytes.length,p=>this.buffer(4,out=>{
                wasm.HEAPU8.set(bytes,p);check(wasm._nautilus_create_universe(p,seed,playerId,planetId,style,Number(starterKit),out));return this.view(out,4).getUint32(0,true);
            }));
        }
        buffer(size,fn){
            const p=this.wasm._malloc(Math.max(size,1));
            if(!p)throw Error('WASM 内存不足');
            try{return fn(p);}finally{this.wasm._free(p);}
        }
        applyConfig(root,path){
            const text=(value,fn)=>{
                const bytes=new TextEncoder().encode(value+'\0');
                return this.buffer(bytes.length,p=>{this.wasm.HEAPU8.set(bytes,p);return fn(p);});
            };
            const result=text(root,r=>text(path,p=>this.wasm._nautilus_apply_rules(this.context,r,p,0)));
            if(result)throw Error(this.wasm.UTF8ToString(this.wasm._nautilus_tuning_error(this.context)));
            this.catalog=null;
            this.gearCatalog();
        }
        validatePose(){
            if(this.poseFunction)check(this.wasm._nautilus_set_pose_sampler(this.context,this.poseFunction,0));
        }
        view(p,n){return new DataView(this.wasm.HEAPU8.buffer,p,n);}
        // 回调与会话生命周期绑定；指针仅在同步查询期间有效。
        setSpatialQuery(query){
            const wasm=this.wasm;
            const next=query?wasm.addFunction((user,segment,spheres,count,radius,margin,escape)=>{
                try{
                    const buffer=wasm.HEAPU8.buffer;
                    return query(new Float64Array(buffer,segment,6),new Float64Array(buffer,spheres,count*4),count,radius,margin,escape);
                }catch{return -1;}
            },'iiiiiddi'):0;
            try{check(wasm._nautilus_set_spatial_query(this.context,next,0));}
            catch(error){if(next)wasm.removeFunction(next);throw error;}
            if(this.spatialFunction)wasm.removeFunction(this.spatialFunction);
            this.spatialFunction=next;
        }
        // 运动回调与会话绑定；WASM32 C ABI 的请求/响应布局由 C++ 静态断言锁定。
        setMotionProvider(provider){
            if(provider!=null&&(typeof provider.surface!=='function'||typeof provider.vertical!=='function'))
                throw Error('运动提供者必须同时实现 surface 和 vertical');
            const wasm=this.wasm;
            let surface=0,vertical=0;
            try{
                if(provider){
                    surface=wasm.addFunction((user,request,spheres,count,result)=>{
                        try{
                            const v=this.view(request,80);
                            const q={p:vector(v,0),f:vector(v,24),distance_m:v.getFloat64(48,true),
                                radius_m:v.getFloat64(56,true),clearance_m:v.getFloat64(64,true),
                                avoid:v.getInt32(72,true)!==0,slide:v.getInt32(76,true)!==0};
                            const actual=provider.surface(q,new Float64Array(wasm.HEAPU8.buffer,spheres,count*4),count);
                            if(actual?.p?.length!==3||actual?.f?.length!==3||
                                ![...actual.p,...actual.f].every(Number.isFinite)||typeof actual.blocked!=='boolean')return -1;
                            const out=this.view(result,56);
                            for(let i=0;i<3;i++){out.setFloat64(i*8,actual.p[i],true);out.setFloat64(24+i*8,actual.f[i],true);}
                            out.setInt32(48,Number(actual.blocked),true);return 0;
                        }catch{return -1;}
                    },'iiiiii');
                    vertical=wasm.addFunction((user,height,speed,gravity,dt,result)=>{
                        try{
                            const actual=provider.vertical(height,speed,gravity,dt);
                            if(actual?.length!==2||!Array.from(actual).every(Number.isFinite))return -1;
                            const out=this.view(result,16);
                            out.setFloat64(0,actual[0],true);out.setFloat64(8,actual[1],true);return 0;
                        }catch{return -1;}
                    },'iiddddi');
                }
                check(wasm._nautilus_set_motion_provider(this.context,surface,vertical,0));
            }catch(error){
                if(surface)wasm.removeFunction(surface);
                if(vertical)wasm.removeFunction(vertical);
                throw error;
            }
            if(this.surfaceFunction)wasm.removeFunction(this.surfaceFunction);
            if(this.verticalFunction)wasm.removeFunction(this.verticalFunction);
            this.surfaceFunction=surface;this.verticalFunction=vertical;
        }
        setPoseSampler(sampler){
            // 目录必须预加载；同步采样回调期间禁止再次进入游戏 API。
            this.gearCatalog();
            const wasm=this.wasm,decoder=new TextDecoder();
            const next=sampler?wasm.addFunction((user,request,result)=>{
                try{
                    const v=this.view(request,136),bytes=wasm.HEAPU8.subarray(request+88,request+136),end=bytes.indexOf(0);
                    const q={actor_id:v.getBigUint64(0,true),serial:v.getBigUint64(8,true),origin:vector(v,16),forward:vector(v,40),
                        phase:v.getFloat64(64,true),kind:v.getUint32(72,true),gear:v.getUint32(76,true),socket:v.getUint32(80,true),
                        animation:decoder.decode(end<0?bytes:bytes.subarray(0,end))};
                    q.visual=this.catalog.byIndex[q.gear]?.visual;
                    const frame=sampler(q);
                    if(!frame||frame.length!==4||frame.some(p=>p.length!==3||!p.every(Number.isFinite)))return -1;
                    const out=this.view(result,96);
                    frame.forEach((p,i)=>p.forEach((x,j)=>out.setFloat64(i*24+j*8,x,true)));
                    return 0;
                }catch(error){console.error('combat pose sampling failed',error);return -1;}
            },'iiii'):0;
            try{check(wasm._nautilus_set_pose_sampler(this.context,next,0));}
            catch(error){if(next)wasm.removeFunction(next);throw error;}
            if(this.poseFunction)wasm.removeFunction(this.poseFunction);
            this.poseFunction=next;
        }
        equipItem(id,targetSlot=-1){check(this.wasm._nautilus_equip_item(this.context,BigInt(id),targetSlot));}
        unequipSlot(slot,bag=-1,cell=0xffffffff){check(this.wasm._nautilus_unequip_slot(this.context,slot,bag,cell));}
        moveItem(id,bag,cell=0xffffffff){check(this.wasm._nautilus_move_item(this.context,BigInt(id),bag,cell));}
        renameBag(bag,name){
            if(name.includes('\0'))throw Error('无效背包名');
            const bytes=new TextEncoder().encode(name+'\0');
            return this.buffer(bytes.length,p=>{this.wasm.HEAPU8.set(bytes,p);check(this.wasm._nautilus_rename_bag(this.context,bag,p));});
        }
        input(walk,steer,flags,action=0){check(this.wasm._nautilus_submit_input(this.context,walk,steer,flags,action));}
        update(ms){return this.buffer(4,p=>{check(this.wasm._nautilus_update(this.context,ms,p));return this.view(p,4).getUint32(0,true);});}
        pause(){check(this.wasm._nautilus_pause(this.context));}
        readBushes(p,count){
            const v=this.view(p,count*32);
            return Array.from({length:count},(_,i)=>({p:vector(v,i*32),ready:v.getFloat64(i*32+24,true)}));
        }
        gearCatalog(){
            if(this.catalog)return this.catalog;
            const byIndex=[null],byDefinition=new Map(),decoder=new TextDecoder();
            const count=this.wasm._nautilus_gear_count(this.context);
            this.buffer(352,p=>{
                for(let id=1;id<=count;id++){
                    check(this.wasm._nautilus_get_gear_info(this.context,id,p));
                    const v=this.view(p,352),str=o=>{const bytes=this.wasm.HEAPU8.subarray(p+o,p+o+64),n=bytes.indexOf(0);return decoder.decode(n<0?bytes:bytes.subarray(0,n));};
                    const row={slot:v.getUint32(0,true),projectile:!!v.getUint32(4,true),guard:!!v.getUint32(8,true),gather:!!v.getUint32(12,true),heavy:!!v.getUint32(16,true),definition_id:str(20),name:str(84),visual:str(148),icon:str(212),blade:str(276),attack:!!v.getUint32(340,true),attack_socket:v.getUint32(344,true),occupies_off_hand:!!v.getUint32(348,true)};
                    byIndex.push(row);byDefinition.set(row.definition_id,row);
                }
            });
            return this.catalog={byIndex,byDefinition};
        }
        equipment(){
            const catalog=this.gearCatalog();
            return this.buffer(7*4,p=>{
                check(this.wasm._nautilus_get_equipped_gears(this.context,p,7));
                const v=this.view(p,28);
                return Array.from({length:7},(_,i)=>catalog.byIndex[v.getUint32(i*4,true)]||null);
            });
        }
        combatActors(){
            const catalog=this.gearCatalog(),decoder=new TextDecoder();
            return this.buffer(4,countPtr=>{
                check(this.wasm._nautilus_get_combat_actors(this.context,0,0,countPtr));
                const count=this.view(countPtr,4).getUint32(0,true);
                return this.buffer(count*448,p=>{
                    check(this.wasm._nautilus_get_combat_actors(this.context,p,count,countPtr));
                    const v=this.view(p,count*448),rows=new Map();
                    for(let i=0;i<count;i++){
                        const o=i*448,raw=this.wasm.HEAPU8.subarray(p+o+160,p+o+208),end=raw.indexOf(0);
                        const clip=offset=>{const bytes=this.wasm.HEAPU8.subarray(p+o+offset,p+o+offset+48),n=bytes.indexOf(0);return decoder.decode(n<0?bytes:bytes.subarray(0,n));};
                        const equipped=Array.from({length:7},(_,slot)=>catalog.byIndex[v.getUint32(o+128+slot*4,true)]||null);
                        const gear=catalog.byIndex[v.getUint32(o+124,true)];
                        rows.set(v.getBigUint64(o,true),{height:v.getFloat64(o+8,true),dodge_phase:v.getFloat64(o+16,true),
                            switch_phase:v.getFloat64(o+24,true),elapsed:v.getFloat64(o+32,true),duration:v.getFloat64(o+40,true),
                            windup:v.getFloat64(o+48,true),active:v.getFloat64(o+56,true),charge:v.getFloat64(o+64,true),prepare:v.getFloat64(o+72,true),
                            evade:vector(v,o+88),stance:v.getUint32(o+112,true),stage:v.getUint32(o+116,true),flags:v.getUint32(o+120,true),
                            projectile:!!gear?.projectile,equipment_visuals:equipped.filter((x,slot)=>x&&!(slot===1&&equipped[0]?.occupies_off_hand)).map(x=>x.visual),held_info:equipped[0],
                            moving:!!v.getUint32(o+156,true),animation:decoder.decode(end<0?raw:raw.subarray(0,end)),serial:v.getBigUint64(o+208,true),pose_phase:v.getFloat64(o+216,true),guard_phase:v.getFloat64(o+224,true),world_origin:vector(v,o+232),guard_gear:v.getUint32(o+256,true),primary_binding:{gear:v.getUint32(o+264,true),kind:v.getUint32(o+268,true)},secondary_binding:{gear:v.getUint32(o+272,true),kind:v.getUint32(o+276,true)},guard_animation:clip(280),aim_animation:clip(328),switch_animation:clip(376),action_direction:vector(v,o+424)});
                    }
                    return rows;
                });
            });
        }
        arrows(){
            return this.buffer(4,countPtr=>{
                check(this.wasm._nautilus_get_arrows(this.context,0,0,countPtr));
                const count=this.view(countPtr,4).getUint32(0,true);
                return this.buffer(count*56,p=>{
                    check(this.wasm._nautilus_get_arrows(this.context,p,count,countPtr));
                    const v=this.view(p,count*56);
                    return Array.from({length:count},(_,i)=>({id:v.getBigUint64(i*56,true),p:vector(v,i*56+8),direction:vector(v,i*56+32)}));
                });
            });
        }
        snapshot(){
            // 先读头部，再按实际数量分配角色行。
            const bytes=128;
            return this.buffer(bytes,p=>{
                check(this.wasm._nautilus_get_snapshot(this.context,p));
                const actorCount=this.view(p,bytes).getUint32(112,true);
                const actors=this.buffer(actorCount*80,rows=>{
                    check(this.wasm._nautilus_get_actors(this.context,rows,actorCount));
                    const v=this.view(rows,actorCount*80);
                    return Array.from({length:actorCount},(_,i)=>{
                    const o=i*80;return {p:vector(v,o),f:vector(v,o+24),id:v.getBigUint64(o+48,true),
                        hp:v.getFloat32(o+56,true),max_health:v.getFloat32(o+60,true),attack:v.getFloat32(o+64,true),
                        kind:kinds[v.getUint32(o+68,true)],mode:modes[v.getUint32(o+72,true)]};
                    });
                });
                const v=this.view(p,bytes);
                const count=v.getUint32(108,true),result={player:actors[0],animals:actors.slice(1),rock:vector(v,0),home:vector(v,24),
                    radius:v.getFloat64(48,true),height:v.getFloat64(56,true),swing:v.getFloat64(64,true),swing_duration:v.getFloat64(72,true),
                    tick:v.getBigUint64(80,true),friendship:Number(v.getBigUint64(88,true)),berries:v.getUint32(96,true),
                    stance:stances[v.getUint32(100,true)],message:messages[v.getUint32(104,true)],bush_count:count,equipment_mask:v.getUint32(116,true),dodge_phase:v.getFloat64(120,true)};
                result.combat_actors=this.combatActors();result.arrows=this.arrows();
                result.equipment=this.equipment();
                result.equipment_visuals=result.equipment.filter((row,slot)=>row&&!(slot===1&&result.equipment[0]?.occupies_off_hand)).map(row=>row.visual);
                result.held_info=result.equipment[0];
                result.bushes=this.buffer(count*32,b=>{check(this.wasm._nautilus_get_bushes(this.context,b,count));return this.readBushes(b,count);});
                result.shop=this.shop();result.planet=this.planet();result.estate=this.estate(result.planet.resource_count);
                result.universe=this.universe();result.climate=this.weather(result.universe.current_planet_id);return result;
            });
        }
        scenery(){
            return this.buffer(4,countPtr=>{
                check(this.wasm._nautilus_get_scenery(this.context,0,0,countPtr));
                const count=this.view(countPtr,4).getUint32(0,true);
                return this.buffer(count*40,p=>{
                    check(this.wasm._nautilus_get_scenery(this.context,p,count,countPtr));
                    const v=this.view(p,count*40);
                    return Array.from({length:count},(_,i)=>{
                        const o=i*40;return {p:vector(v,o),radius_m:v.getFloat64(o+24,true),kind:v.getUint32(o+32,true)};
                    });
                });
            });
        }
        attributes(){
            return this.buffer(32,p=>{
                check(this.wasm._nautilus_get_player_attributes(this.context,p));
                const v=this.view(p,32),out={};
                ['health','max_health','stamina','max_stamina','attack','defense','movement_speed_mps'].forEach((k,i)=>out[k]=v.getFloat32(i*4,true));
                return out;
            });
        }
        inventory(){
            const catalog=this.gearCatalog();
            // 固定 C ABI：头部 40 字节、物品行 192 字节。
            return this.buffer(40,p=>{
                check(this.wasm._nautilus_get_player_inventory(this.context,p,0,0));
                const count=this.view(p,40).getUint32(36,true);
                return this.buffer(count*192,rows=>{
                    check(this.wasm._nautilus_get_player_inventory(this.context,p,rows,count));
                    const h=this.view(p,40),out={};
                    ['gold','bag_weight_g','bag_max_weight_g'].forEach((k,i)=>out[k]=h.getBigUint64(i*8,true));
                    ['bag_slots','bag_count','bag_used','item_count'].forEach((k,i)=>out[k]=h.getUint32(24+i*4,true));
                    out.items=this.readItemRows(rows,count,catalog);
                    out.bag_names=this.buffer(out.bag_count*64,names=>{
                        check(this.wasm._nautilus_get_bag_names(this.context,names,out.bag_count));
                        return Array.from({length:out.bag_count},(_,i)=>this.fixedString(names+i*64,64));
                    });
                    return out;
                });
            });
        }
        fixedString(ptr,length){
            const bytes=this.wasm.HEAPU8.subarray(ptr,ptr+length);
            const end=bytes.indexOf(0);
            return new TextDecoder().decode(end<0?bytes:bytes.subarray(0,end));
        }
        readItemRows(ptr,count,catalog=this.gearCatalog()){
            const view=this.view(ptr,count*192);
            return Array.from({length:count},(_,i)=>{
                const offset=i*192,base=ptr+offset;
                const definition_id=this.fixedString(base+16,64);
                return {id:view.getBigUint64(offset,true),quantity:view.getUint32(offset+8,true),slot:view.getInt32(offset+12,true),
                    definition_id,icon:catalog.byDefinition.get(definition_id)?.icon,name:this.fixedString(base+80,64),
                    category:this.fixedString(base+144,32),target_slot:view.getInt32(offset+176,true),
                    bag_index:view.getInt32(offset+180,true),slot_index:view.getUint32(offset+184,true)};
            });
        }
        checkHome(code){
            if(!code)return;
            const errors={1:'设施或物品已失效。',7:'当前无法对该目标执行此操作。',9:'请靠近设施或家园工作台。',
                10:'材料、物品或建筑套件不足。',11:'目标容器空间不足。',12:'设施正在使用或仍有物品，请先取出。',
                13:'作物或丹药尚未就绪。',14:'生命值已满。',15:'位置被占用，请移动或转向。'};
            const error=new Error(errors[code]||('家园操作失败（'+code+'）'));
            error.code=code;throw error;
        }
        buildOption(kind){
            return this.buffer(80,p=>{
                this.checkHome(this.wasm._nautilus_get_build_option(this.context,kind,p));
                const v=this.view(p,80);
                return {kind:v.getUint32(0,true),wood:v.getUint32(4,true),stone:v.getUint32(8,true),
                    owned:v.getUint32(12,true),name:this.fixedString(p+16,64)};
            });
        }
        homeProcess(kind){
            return this.buffer(152,p=>{
                this.checkHome(this.wasm._nautilus_get_home_process(this.context,kind,p));
                const v=this.view(p,152);
                return {duration:v.getFloat64(0,true),heal:v.getFloat64(8,true),inputCount:v.getUint32(16,true),
                    outputCount:v.getUint32(20,true),input:this.fixedString(p+24,64),output:this.fixedString(p+88,64)};
            });
        }
        previewBuilding(kind,rotation){
            return this.buffer(64,p=>this.buffer(4,ok=>{
                this.checkHome(this.wasm._nautilus_preview_building(this.context,kind,rotation,p,ok));
                return {...this.readBuildings(p,1)[0],allowed:!!this.view(ok,4).getUint32(0,true)};
            }));
        }
        constructionToolEquipped(){return !!this.wasm._nautilus_is_construction_tool_equipped(this.context);}
        craftBuilding(kind){this.checkHome(this.wasm._nautilus_craft_building(this.context,kind));}
        placeBuilding(kind,rotation){this.checkHome(this.wasm._nautilus_place_building(this.context,kind,rotation));}
        removeBuilding(id){this.checkHome(this.wasm._nautilus_remove_building(this.context,BigInt(id)));}
        facility(id){
            return this.buffer(32,p=>{
                this.checkHome(this.wasm._nautilus_get_facility(this.context,BigInt(id),p));
                const v=this.view(p,32);
                return {id:String(v.getBigUint64(0,true)),remaining_ms:Number(v.getBigUint64(8,true)),
                    kind:v.getUint32(16,true),phase:v.getUint32(20,true),item_count:v.getUint32(24,true),capacity:v.getUint32(28,true)};
            });
        }
        warehouseItems(id){
            return this.buffer(4,n=>{
                const get=(p,cap)=>this.checkHome(this.wasm._nautilus_get_warehouse_items(this.context,BigInt(id),p,cap,n));
                get(0,0);const count=this.view(n,4).getUint32(0,true);
                return this.buffer(count*192,rows=>{get(rows,count);return this.readItemRows(rows,count);});
            });
        }
        facilityAction(id,operation,item=0n,quantity=1){
            this.checkHome(this.wasm._nautilus_facility_action(this.context,BigInt(id),operation,BigInt(item),quantity));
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
            return this.buffer(32,p=>{
                check(this.wasm._nautilus_get_planet(this.context,p));const v=this.view(p,32),out={};
                ['style','seed','generator_version','resource_count','weather','collection_mask','width','height'].forEach((k,i)=>out[k]=v.getUint32(i*4,true));
                return out;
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
            return this.buffer(56,p=>{
                check(this.wasm._nautilus_get_home(this.context,p));const v=this.view(p,56);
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
            this.catalog=null;
        }
        dispose(){
            if(this.context)this.wasm._nautilus_destroy(this.context);
            this.context=0;
            for(const key of ['spatialFunction','surfaceFunction','verticalFunction','poseFunction']){
                if(this[key])this.wasm.removeFunction(this[key]);
                this[key]=0;
            }
        }
    }
    root.NautilusClient=NautilusClient;
    if(typeof module!=='undefined'&&module.exports)module.exports=NautilusClient;
})(globalThis);
