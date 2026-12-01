// JS 仅完成 WASM ABI 数据编解码；所有业务规则在 C++ 中执行。
(function(root){
    const messages=['前方的红果熟了，靠近后按 E 采摘。','绒耳兔吃掉了浆果，向你靠近了一点。','附近没有成熟的浆果。','背包已满。',
        '采到一颗浆果。靠近兔子喂食，或换个地方种下。','先获得浆果或种子。','离其他果丛再远一点。','已种下浆果，稍后会结果。',
        '你在家门口醒来了。','小动物回窝休养了。','挡住了正面冲撞，受到的伤害降低。','被冲撞了！转向侧面避开下一击。',
        '绒耳兔受惊跑开了。','壳角兽开始刨地，快躲开！','举起工具……','挥了一下，目标不在前方近处。','果园已满。','请靠近家园商店。','交易成功。','交易失败：余额、库存或容量不足。','已拥有钢制工具。','已穿戴钢制工具。'];
    const kinds=['player','rabbit','beast'],modes=['idle','windup','charge','recover','stunned','flee','rest'],stances=['walk','sprint','crouch','guard'];
    const check=e=>{if(e!==0)throw new Error('Nautilus API 错误码 '+e);};
    const vector=(v,o)=>[v.getFloat64(o,true),v.getFloat64(o+8,true),v.getFloat64(o+16,true)];
    const writeVector=(v,o,p)=>p.forEach((x,k)=>v.setFloat64(o+k*8,x,true));
    class NautilusClient{
        constructor(wasm,seed=1){
            this.wasm=wasm;
            const bytes=new TextEncoder().encode('/nautilus\0');
            this.context=this.buffer(bytes.length,p=>this.buffer(4,out=>{
                wasm.HEAPU8.set(bytes,p);check(wasm._nautilus_create(p,seed,out));return this.view(out,4).getUint32(0,true);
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
                result.shop=this.shop();return result;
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
        save(){
            const count=this.snapshot().bush_count;
            return this.buffer(120,p=>this.buffer(count*32,b=>{
                check(this.wasm._nautilus_save_v2(this.context,p,b,count));
                const v=this.view(p,120);
                return {version:v.getUint32(64,true),player:{p:vector(v,0),f:vector(v,24),hp:v.getFloat64(48,true)},
                    berries:v.getUint32(68,true),friendship:Number(v.getBigUint64(56,true)),bushes:this.readBushes(b,count),
                    gold:Number(v.getBigUint64(80,true)),merchant_gold:Number(v.getBigUint64(88,true)),seeds:v.getUint32(96,true),merchant_berries:v.getUint32(100,true),merchant_seeds:v.getUint32(104,true),tool_owned:v.getUint32(108,true),tool_equipped:v.getUint32(112,true)};
            }));
        }
        restore(s){
            // 只检查编码类型和整数范围，避免 JS 向固定宽度 ABI 转换时截断；游戏校验由 C++ 完成。
            const vec=p=>Array.isArray(p)&&p.length===3&&p.every(x=>typeof x==='number');
            if(!s||![1,2].includes(s.version)||!vec(s.player?.p)||!vec(s.player?.f)||typeof s.player.hp!=='number'||
                !Number.isSafeInteger(s.friendship)||s.friendship<0||!Number.isInteger(s.berries)||s.berries<0||s.berries>0xffffffff||
                !Array.isArray(s.bushes)||!s.bushes.length||s.bushes.length>4096||
                !s.bushes.every(b=>vec(b?.p)&&typeof b.ready==='number'))throw Error('存档格式无效');
            if(s.version===2&&(!['gold','merchant_gold'].every(k=>Number.isSafeInteger(s[k])&&s[k]>=0)||
                !['seeds','merchant_berries','merchant_seeds','tool_owned','tool_equipped'].every(k=>Number.isInteger(s[k])&&s[k]>=0&&s[k]<=0xffffffff)))
                throw Error('经济存档格式无效');
            const size=s.version===2?120:80;
            this.buffer(size,p=>this.buffer(s.bushes.length*32,b=>{
                const v=this.view(p,size);writeVector(v,0,s.player.p);writeVector(v,24,s.player.f);
                v.setFloat64(48,s.player.hp,true);v.setBigUint64(56,BigInt(s.friendship),true);
                [s.version,s.berries,s.bushes.length,0].forEach((n,i)=>v.setUint32(64+i*4,n,true));
                const rows=this.view(b,s.bushes.length*32);
                s.bushes.forEach((item,i)=>{writeVector(rows,i*32,item.p);rows.setFloat64(i*32+24,item.ready,true);});
                if(s.version===2){
                    v.setBigUint64(80,BigInt(s.gold),true);v.setBigUint64(88,BigInt(s.merchant_gold),true);
                    [s.seeds,s.merchant_berries,s.merchant_seeds,s.tool_owned,s.tool_equipped,0].forEach((n,i)=>v.setUint32(96+i*4,n,true));
                    check(this.wasm._nautilus_restore_v2(this.context,p,b,s.bushes.length));
                }else check(this.wasm._nautilus_restore(this.context,p,b,s.bushes.length));
            }));
        }
        dispose(){if(this.context)this.wasm._nautilus_destroy(this.context);this.context=0;}
    }
    root.NautilusClient=NautilusClient;
    if(typeof module!=='undefined'&&module.exports)module.exports=NautilusClient;
})(globalThis);
