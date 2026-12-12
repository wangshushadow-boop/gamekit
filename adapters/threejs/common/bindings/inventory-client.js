// 浏览器与 Node 共用 C API 适配；不在 JS 计算物品规则。
(function(root){
    const check=code=>{if(code!==0)throw new Error('Inventory C API 错误码 '+code);};
    class InventoryClient {
        constructor(wasm){
            this.wasm=wasm;this.context=wasm._inventory_create_context();
            if(!this.context)throw new Error('创建背包管理器失败');
        }
        withBuffer(size,fn){
            const p=this.wasm._malloc(size);
            if(!p)throw new Error('WASM 内存分配失败');
            try{return fn(p);}finally{this.wasm._free(p);}
        }
        text(s,fn){
            const bytes=new TextEncoder().encode(s+'\0');
            return this.withBuffer(bytes.length,p=>{this.wasm.HEAPU8.set(bytes,p);return fn(p);});
        }
        view(p,size){return new DataView(this.wasm.HEAPU8.buffer,p,size);}
        load(path){this.text(path,p=>check(this.wasm._inventory_load_template(this.context,p)));}
        create(slots,weight){
            return this.withBuffer(8,p=>{check(this.wasm._inventory_create(this.context,slots,BigInt(weight),p));return this.view(p,8).getBigUint64(0,true);});
        }
        add(id,definition,quantity){return this.text(definition,p=>this.wasm._inventory_add(this.context,id,p,quantity));}
        move(source,item,target,slot){return this.wasm._inventory_move_item(this.context,source,item,target,slot);}
        remove(id,item,quantity){return this.wasm._inventory_remove(this.context,id,item,quantity);}
        split(id,item,quantity){return this.withBuffer(8,p=>this.wasm._inventory_split(this.context,id,item,quantity,p));}
        merge(id,source,target){return this.wasm._inventory_merge(this.context,id,source,target);}
        transfer(a,b,item,quantity){return this.withBuffer(8,p=>this.wasm._inventory_transfer(this.context,a,b,item,quantity,p));}
        snapshot(id){
            const info=this.withBuffer(32,p=>{
                check(this.wasm._inventory_get_info(this.context,id,p));
                const v=this.view(p,32);
                return {max_weight_g:v.getBigUint64(8,true),weight_g:v.getBigUint64(16,true),max_slots:v.getUint32(24,true),used_slots:v.getUint32(28,true)};
            });
            const stride=this.wasm._inventory_get_item_stride();
            if(stride!==88)throw new Error('快照 ABI 不匹配');
            const items=info.used_slots?this.withBuffer(info.used_slots*stride,p=>{
                check(this.wasm._inventory_get_items(this.context,id,info.used_slots,p));
                const v=this.view(p,info.used_slots*stride),result=[];
                for(let i=0;i<info.used_slots;i++){
                    const o=i*stride, bytes=this.wasm.HEAPU8.subarray(p+o+24,p+o+88);
                    result.push({id:v.getBigUint64(o,true),quantity:v.getUint32(o+8,true),max_stack:v.getUint32(o+12,true),unit_weight_g:v.getUint32(o+16,true),slot_index:v.getUint32(o+20,true),definition_id:new TextDecoder().decode(bytes.subarray(0,bytes.indexOf(0)))});
                }
                return result;
            }):[];
            return {...info,items};
        }
        dispose(){if(this.context)this.wasm._inventory_destroy_context(this.context);this.context=0;}
    }
    root.InventoryClient=InventoryClient;
    if(typeof module!=='undefined'&&module.exports)module.exports=InventoryClient;
})(globalThis);
