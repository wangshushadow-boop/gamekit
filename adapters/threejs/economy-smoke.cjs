const assert=require('node:assert/strict'),fs=require('node:fs'),path=require('node:path');
(async()=>{
    const dir=path.resolve(process.argv[2]||'build/web/site');
    const w=await require(path.join(dir,'economy.js'))({wasmBinary:fs.readFileSync(path.join(dir,'economy.wasm'))});
    const ptrs=[];const alloc=n=>{const p=w._malloc(n);assert.ok(p);ptrs.push(p);return p;};
    const view=(p,n)=>new DataView(w.HEAPU8.buffer,p,n);
    const text=s=>{const bytes=new TextEncoder().encode(s+'\0'),p=alloc(bytes.length);w.HEAPU8.set(bytes,p);return p;};
    const e=w._economy_create_context(),i=w._inventory_create_context();assert.ok(e&&i);
    try{
        const gold=text('gold'),market=text('market.basic'),bread=text('bread'),out=alloc(8);
        assert.equal(w._economy_register_currency(e,gold),0);
        assert.equal(w._economy_load_template(e,text('/economy/example.yaml')),0);
        assert.equal(w._inventory_load_template(i,text('/economy/bread.yaml')),0);
        const wallet=()=>{assert.equal(w._economy_create_wallet(e,gold,out),0);return view(out,8).getBigUint64(0,true);};
        const bag=()=>{assert.equal(w._inventory_create(i,8,10000n,out),0);return view(out,8).getBigUint64(0,true);};
        const p=wallet(),s=wallet(),b=bag(),stock=bag();
        assert.equal(w._economy_deposit(e,1n,p,100n),0);assert.equal(w._economy_deposit(e,2n,s,100n),0);
        assert.equal(w._inventory_add(i,stock,bread,10),0);
        const buy=()=>w._economy_buy(e,i,3n,market,bread,2,p,s,b,stock);
        assert.equal(buy(),0);assert.equal(buy(),0);
        assert.equal(w._economy_sell(e,i,4n,market,bread,1,p,s,b,stock),0);
        assert.equal(w._economy_get_balance(e,p,out),0);assert.equal(view(out,8).getBigUint64(0,true),93n);
        const stride=w._economy_get_record_stride();assert.equal(stride,248);
        assert.equal(w._economy_get_ledger_count(e),4n);
        const records=alloc(stride*4),written=alloc(4);
        assert.equal(w._economy_get_ledger(e,0n,records,4,written),0);assert.equal(view(written,4).getUint32(0,true),4);
        assert.equal(view(records+stride*2,stride).getBigUint64(24,true),10n);
        console.log('Economy WASM transaction and replay passed');
    }finally{w._economy_destroy_context(e);w._inventory_destroy_context(i);for(const p of ptrs)w._free(p);}
})().catch(e=>{console.error(e);process.exitCode=1;});
