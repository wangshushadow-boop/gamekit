// 业务适配层：角色属性、物品与装备归属由已有 C API 管理。
import '../inventory-client.js';
const check=(code,operation)=>{if(code!==0)throw new Error(operation+' 失败: '+code);};
export class GameKit {
    constructor(wasm,config){
        this.wasm=wasm;this.config=config;
        this.inventory=new globalThis.InventoryClient(wasm);
        this.characters=wasm._character_create_context();
        this.equipment=wasm._equipment_create_context(this.characters,this.inventory.context);
        if(!this.characters||!this.equipment)throw new Error('创建 Game Kit Context 失败');
        for(const kind of ['player','rabbit','beast'])
            this.text('/nautilus/character/'+kind+'.yaml',p=>check(wasm._character_load_template(this.characters,p),'角色模板'));
        for(const name of ['berry','tool'])this.inventory.load('/nautilus/inventory/'+name+'.yaml');
        this.text('/nautilus/equipment/tool.yaml',p=>check(wasm._equipment_load_template(this.equipment,p),'装备模板'));
        // 工具袋独占一个槽位，保证死亡换角色时工具可无损卸下。
        this.bag=this.inventory.create(config.bag_slots,config.bag_weight_g);
        this.toolBag=this.inventory.create(1,config.tool_bag_weight_g);
        check(this.inventory.add(this.toolBag,'nautilus_tool',1),'创建工具');
        this.tool=this.inventory.snapshot(this.toolBag).items[0].id;
    }
    text(s,fn){return this.inventory.text(s,fn);}
    create(kind){
        const w=this.wasm,i=this.inventory;
        const id=i.withBuffer(8,out=>this.text('nautilus_'+kind,p=>{
            check(w._character_create(this.characters,p,0,0,0,0,0,out),'创建角色');
            return i.view(out,8).getBigUint64(0,true);
        }));
        if(kind==='player'){
            check(w._equipment_attach(this.equipment,id,this.toolBag),'绑定装备');
            check(w._equipment_equip(this.equipment,id,0,this.tool),'穿戴工具');
        }
        return id;
    }
    destroy(kind,id){
        const w=this.wasm;
        if(kind==='player'){
            check(w._equipment_unequip(this.equipment,id,0),'卸下工具');
            check(w._equipment_detach(this.equipment,id),'解除装备绑定');
        }
        check(w._character_destroy(this.characters,id),'销毁角色');
    }
    snapshot(id){
        const w=this.wasm,i=this.inventory;
        if(w._character_get_snapshot_stride()!==80)throw new Error('Character ABI 不匹配');
        return i.withBuffer(8,ids=>i.withBuffer(80,out=>{
            i.view(ids,8).setBigUint64(0,id,true);
            check(w._character_get_snapshots(this.characters,ids,1,out),'读取角色');
            const v=i.view(out,80);check(v.getInt32(76,true),'角色快照');
            return {hp:v.getFloat32(64,true),max_health:v.getFloat32(44,true),attack:v.getFloat32(52,true),
                defense:v.getFloat32(56,true),speed:v.getFloat32(60,true),alive:v.getUint32(72,true)!==0};
        }));
    }
    health(id,delta){
        check(this.wasm._character_apply_health_delta(this.characters,id,delta,0),'生命结算');
        return this.snapshot(id);
    }
    berries(){
        return this.inventory.snapshot(this.bag).items.filter(i=>i.definition_id==='nautilus_berry').reduce((n,i)=>n+i.quantity,0);
    }
    addBerry(quantity=1){return this.inventory.add(this.bag,'nautilus_berry',quantity)===0;}
    takeBerry(){
        const item=this.inventory.snapshot(this.bag).items.find(i=>i.definition_id==='nautilus_berry');
        if(!item)return false;
        check(this.inventory.remove(this.bag,item.id,1),'消耗浆果');
        return true;
    }
}
