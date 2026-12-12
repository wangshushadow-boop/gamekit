// 独立 WASM 适配器。规则和输入均为普通数值；不保存游戏角色状态。
(function(root){
    const check=e=>{if(e)throw new Error('Combat C API 错误码 '+e);};
    class CombatClient {
        constructor(wasm){
            this.wasm=wasm;
            if(wasm._combat_get_attack_input_stride()!==48||wasm._combat_get_attack_result_stride()!==28)
                throw new Error('Combat ABI 不匹配');
        }
        withBuffer(n,fn){
            const p=this.wasm._malloc(n);
            if(!p)throw new Error('WASM 内存分配失败');
            try{return fn(p);}finally{this.wasm._free(p);}
        }
        view(p,n){return new DataView(this.wasm.HEAPU8.buffer,p,n);}
        text(s,fn){
            const bytes=new TextEncoder().encode(s+'\0');
            return this.withBuffer(bytes.length,p=>{this.wasm.HEAPU8.set(bytes,p);return fn(p);});
        }
        load(path,id){
            const w=this.wasm,c=w._combat_create_context();
            if(!c)throw new Error('创建规则 Context 失败');
            try{
                this.text(path,p=>check(w._combat_load_template(c,p)));
                return this.withBuffer(48,out=>this.text(id,p=>{
                    check(w._combat_get_rule(c,p,out));
                    const v=this.view(out,48);
                    return {defense_rule:v.getUint32(0,true),armor_scale:v.getFloat32(4,true),range_m:v.getFloat32(8,true),
                        half_angle_deg:v.getFloat32(12,true),hit_probability:v.getFloat32(16,true),damage_multiplier:v.getFloat32(20,true),
                        critical_rate:v.getFloat32(24,true),critical_multiplier:v.getFloat32(28,true),
                        stages:v.getUint32(32,true),mitigation:[36,40,44].map(offset=>v.getUint32(offset,true))};
                }));
            }finally{w._combat_destroy_context(c);}
        }
        writeRule(p,r){
            const v=this.view(p,48);v.setUint32(0,r.defense_rule,true);
            v.setUint32(32,r.stages,true);
            for(let i=0;i<3;++i)v.setUint32(36+4*i,r.mitigation[i],true);
            ['armor_scale','range_m','half_angle_deg','hit_probability','damage_multiplier','critical_rate','critical_multiplier'].forEach((k,i)=>v.setFloat32(4+i*4,r[k],true));
        }
        writeInput(p,i){
            const v=this.view(p,48);v.setUint32(0,i.hit.mode,true);v.setUint32(4,i.hit.external_hit??0,true);
            [i.hit.distance_m??0,i.hit.angle_deg??0,i.hit.hit_roll,i.damage.attack,i.damage.critical_roll,
                i.defense.defense,i.defense.resistance,i.defense.block_rate,i.defense.block_damage_multiplier,i.defense.block_roll]
                .forEach((x,k)=>v.setFloat32(8+k*4,x,true));
        }
        readResult(p){
            const v=this.view(p,28);
            return {error:v.getInt32(0,true),hit:v.getUint32(4,true)!==0,critical:v.getUint32(8,true)!==0,
                blocked:v.getUint32(12,true)!==0,raw_damage:v.getFloat32(16,true),damage_reduction:v.getFloat32(20,true),final_damage:v.getFloat32(24,true)};
        }
        resolve(r,i){
            return this.withBuffer(48,rule=>this.withBuffer(48,input=>this.withBuffer(28,out=>{
                this.writeRule(rule,r);this.writeInput(input,i);
                check(this.wasm._combat_resolve_attack(rule,input,out));return this.readResult(out);
            })));
        }
        resolveBatch(r,inputs){
            return this.withBuffer(48,rule=>{
                this.writeRule(rule,r);
                if(!inputs.length){
                    check(this.wasm._combat_resolve_attacks(rule,0,0,0));
                    return [];
                }
                return this.withBuffer(inputs.length*48,input=>this.withBuffer(inputs.length*28,out=>{
                    inputs.forEach((i,k)=>this.writeInput(input+k*48,i));
                    check(this.wasm._combat_resolve_attacks(rule,input,inputs.length,out));
                    return inputs.map((_,k)=>this.readResult(out+k*28));
                }));
            });
        }
    }
    root.CombatClient=CombatClient;
    if(typeof module!=='undefined'&&module.exports)module.exports=CombatClient;
})(globalThis);
