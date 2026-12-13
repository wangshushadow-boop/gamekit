(function(root){
    class SpatialClient {
        constructor(wasm){this.wasm=wasm;}

        query(q,candidates){
            // 单块内存依次存放查询、按 8 字节对齐的候选和输出掩码。
            const w=this.wasm,count=candidates.length;
            const size=32+count*20;
            if(size>0xffffffff)throw new RangeError('候选数量超出 WASM 地址范围');
            const base=w._malloc(size);
            if(!base)throw new Error('WASM 内存分配失败');
            try{
                const view=new DataView(w.HEAPU8.buffer,base,size);
                view.setUint32(0,q.shape,true);
                [q.origin_x,q.origin_z,q.forward_x??0,q.forward_z??0,q.radius_m,q.half_angle_deg??0]
                    .forEach((value,i)=>view.setFloat32(4+i*4,value,true));
                candidates.forEach((candidate,i)=>{
                    const offset=32+i*16;
                    view.setBigUint64(offset,BigInt(candidate.id),true);
                    view.setFloat32(offset+8,candidate.x,true);
                    view.setFloat32(offset+12,candidate.z,true);
                });
                const mask=32+count*16;
                const error=w._spatial_query_targets(base,base+32,count,base+mask);
                if(error)throw new Error('Spatial C API 错误码 '+error);
                return candidates.map((_,i)=>view.getUint32(mask+4*i,true)!==0);
            }finally{w._free(base);}
        }
    }
    root.SpatialClient=SpatialClient;
    if(typeof module!=='undefined'&&module.exports)module.exports=SpatialClient;
})(globalThis);
