// 复用已有 C API；所有穿戴、交换和属性计算都在 C++ 中执行。
(function(root){
    const InventoryClient=root.InventoryClient||(typeof require!=='undefined'?require('./inventory-client.js'):null);
    const check=code=>{if(code!==0)throw new Error('C API 错误码 '+code);};
    class EquipmentClient{
        constructor(wasm){
            this.wasm=wasm;
            this.inventory=new InventoryClient(wasm);
            this.characters=wasm._character_create_context();
            this.context=wasm._equipment_create_context(this.characters,this.inventory.context);
            if(!this.characters||!this.context){
                if(this.characters)wasm._character_destroy_context(this.characters);
                this.inventory.dispose();throw new Error('创建组合 Context 失败');
            }
            this.character=0n;this.bag=0n;this.attached=false;
        }
        init(){
            const w=this.wasm,i=this.inventory;
            i.text('/character/example.yaml',p=>check(w._character_load_template(this.characters,p)));
            for(const path of ['example.yaml','bread.yaml','steel_sword.yaml','iron_helmet.yaml'])i.load('/inventory/'+path);
            for(const path of ['example.yaml','steel_sword.yaml','iron_helmet.yaml'])
                i.text('/equipment/'+path,p=>check(w._equipment_load_template(this.context,p)));
            this.character=this.createCharacter('infantry_basic',0,0,0,0);
            this.bag=i.create(3,10000);
            check(w._equipment_attach(this.context,this.character,this.bag));this.attached=true;
        }
        createCharacter(definition,x,y,z,yaw_rad){
            const w=this.wasm,i=this.inventory;
            return i.withBuffer(8,out=>i.text(definition,p=>{
                check(w._character_create(this.characters,p,0,x,y,z,yaw_rad,out));
                return i.view(out,8).getBigUint64(0,true);
            }));
        }
        applyHealth(id,delta){return this.wasm._demo_character_apply_health_delta(this.characters,id,delta,0);}
        add(definition,quantity=1){return this.inventory.add(this.bag,definition,quantity);}
        remove(id,quantity=1){return this.inventory.remove(this.bag,id,quantity);}
        split(id,quantity){return this.inventory.split(this.bag,id,quantity);}
        merge(source,target){return this.inventory.merge(this.bag,source,target);}
        health(delta){return this.applyHealth(this.character,delta);}
        stamina(delta){return this.wasm._demo_character_apply_stamina_delta(this.characters,this.character,delta);}
        move(x,y,z,yaw_rad){return this.wasm._character_set_transform(this.characters,this.character,x,y,z,yaw_rad);}
        equip(slot,id){return this.wasm._equipment_equip(this.context,this.character,slot,id);}
        swap(slot,id){return this.wasm._equipment_swap(this.context,this.character,slot,id);}
        unequip(slot){return this.wasm._equipment_unequip(this.context,this.character,slot);}
        characterSnapshot(id){
            const w=this.wasm,i=this.inventory;
            if(w._demo_character_get_snapshot_stride()!==80)throw new Error('角色快照 ABI 不匹配');
            return i.withBuffer(8,ids=>i.withBuffer(80,out=>{
                i.view(ids,8).setBigUint64(0,id,true);
                check(w._demo_character_get_snapshots(this.characters,ids,1,out));
                const v=i.view(out,80);check(v.getInt32(76,true));
                return {id:v.getBigUint64(0,true),x:v.getFloat32(8,true),y:v.getFloat32(12,true),z:v.getFloat32(16,true),yaw_rad:v.getFloat32(20,true),
                    base_attack:v.getFloat32(32,true),attack:v.getFloat32(52,true),base_defense:v.getFloat32(36,true),defense:v.getFloat32(56,true),
                    max_health:v.getFloat32(44,true),max_stamina:v.getFloat32(48,true),movement_speed_mps:v.getFloat32(60,true),
                    health:v.getFloat32(64,true),stamina:v.getFloat32(68,true),alive:v.getUint32(72,true)!==0};
            }));
        }
        snapshot(){
            const w=this.wasm,i=this.inventory;
            if(w._equipment_get_loadout_stride()!==72)throw new Error('装备快照 ABI 不匹配');
            const character=this.characterSnapshot(this.character);
            const slots=i.withBuffer(72,out=>{
                check(w._equipment_get_loadout(this.context,this.character,out));
                const v=i.view(out,72);return Array.from({length:7},(_,k)=>v.getBigUint64(16+k*8,true));
            });
            return {character,slots,bag:i.snapshot(this.bag)};
        }
        // 先卸下并解除绑定，再释放被借用的 Context。
        dispose(){
            if(this.attached){check(this.wasm._equipment_detach(this.context,this.character));this.attached=false;}
            if(this.context)check(this.wasm._equipment_destroy_context(this.context));
            if(this.characters)this.wasm._character_destroy_context(this.characters);
            this.inventory.dispose();this.context=this.characters=0;
        }
    }
    root.EquipmentClient=EquipmentClient;
    if(typeof module!=='undefined'&&module.exports)module.exports=EquipmentClient;
})(globalThis);
