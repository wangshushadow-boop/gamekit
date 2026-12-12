const assert=require('node:assert/strict'),fs=require('node:fs'),path=require('node:path');
(async()=>{
    const dir=path.resolve(process.argv[2]||'build/web/site');
    const w=await require(path.join(dir,'ai.js'))({wasmBinary:fs.readFileSync(path.join(dir,'ai.wasm'))});
    const ptrs=[];const alloc=n=>{const p=w._malloc(n);assert.ok(p);ptrs.push(p);return p;};
    const view=(p,n)=>new DataView(w.HEAPU8.buffer,p,n);
    const text=s=>{const b=new TextEncoder().encode(s+'\0'),p=alloc(b.length);w.HEAPU8.set(b,p);return p;};
    const ctx=w._ai_create_context();assert.ok(ctx);
    try{
        assert.equal(w._ai_load_template(ctx,text('/ai/example.yaml')),0);
        const rule=alloc(32);assert.equal(w._ai_get_rule(ctx,text('infantry_target'),rule),0);
        const ptr=alloc(4),count=alloc(4);
        assert.equal(w._ai_get_behaviors(ctx,text('infantry_target'),ptr,count),0);
        const behaviors=view(ptr,4).getUint32(0,true),size=view(count,4).getUint32(0,true);
        assert.equal(size,3);
        const terms=alloc(32),score=alloc(8);
        [3,2,4,-.5].forEach((value,index)=>view(terms,32).setFloat64(8*index,value,true));
        assert.equal(w._ai_score_behavior(terms,2,score),0);
        assert.equal(view(score,8).getFloat64(0,true),4);
        const candidate=alloc(64),result=alloc(16);
        function row(p,id,d,flags=15){
            const v=view(p,32);v.setBigUint64(0,id,true);[d,0,0,0].forEach((n,i)=>v.setFloat32(8+i*4,n,true));v.setUint32(24,flags,true);v.setUint32(28,0,true);
        }
        row(candidate,2n,2);row(candidate+32,3n,20);
        assert.equal(w._ai_select_target(rule,candidate,2,result),0);assert.equal(view(result,16).getBigUint64(0,true),2n);
        for(const n of [100,1000,10000]){
            const input=alloc(n*16),out=alloc(n*24);
            for(let i=0;i<n;i++){
                const v=view(input+i*16,16);v.setUint32(0,0,true);v.setUint32(4,2,true);
                v.setUint32(8,i%2?2:1,true);v.setFloat32(12,3,true);
            }
            assert.equal(w._ai_decide_batch(rule,input,n,candidate,2,behaviors,size,out),0);
            for(let i=0;i<n;i++){const v=view(out+i*24,24);assert.equal(v.getBigUint64(0,true),2n);assert.equal(v.getUint32(8,true),i%2?205:101);assert.equal(v.getInt32(12,true),0);}
            console.log('AI WASM batch passed:',n);
        }
        const formation=alloc(12),offsets=alloc(36),v=view(formation,12);
        v.setUint32(0,3,true);v.setUint32(4,3,true);v.setFloat32(8,2,true);
        assert.equal(w._ai_calculate_formation(formation,offsets,3),0);assert.equal(view(offsets,36).getFloat32(0,true),-2);
    }finally{w._ai_destroy_context(ctx);for(const p of ptrs)w._free(p);}
})().catch(e=>{console.error(e);process.exitCode=1;});
