#include "nautilus/systems/player_assets_system.hpp"
#include <algorithm>
#include <stdexcept>

namespace nautilus {
namespace inv=gamekit::inventory;
using E=inv::InventoryError;

uint64_t InventorySystem::ensure_warehouse(uint64_t building_id,const WarehouseDefinition& storage,uint32_t level){
    auto entry=warehouse_bags_.try_emplace(building_id).first;
    if(!entry->second){
        const auto created=inventory_.create(storage.capacity(level),storage.weight(level));
        if(!created){warehouse_bags_.erase(entry);throw std::logic_error("创建仓库容器失败");}
        entry->second=created.value;
    }
    return entry->second;
}

void InventorySystem::erase_warehouse(uint64_t building_id){
    auto found=warehouse_bags_.find(building_id);
    if(found==warehouse_bags_.end())return;
    if(inventory_.destroy(found->second)!=E::none)throw std::logic_error("拆除非空仓库");
    warehouse_bags_.erase(found);
}

inv::InventorySnapshot InventorySystem::warehouse_snapshot(uint64_t building_id) const{
    const auto warehouse=warehouse_bags_.find(building_id);
    if(warehouse==warehouse_bags_.end())return {};
    auto snap=inventory_.get_snapshot(warehouse->second);
    if(!snap)throw std::logic_error("读取仓库容器失败");
    return std::move(snap.value);
}

std::vector<nautilus_player_item> InventorySystem::warehouse_items(uint64_t building_id) const{
    std::vector<nautilus_player_item> rows;
    const auto snap=warehouse_snapshot(building_id);
    rows.reserve(snap.items.size());
    for(const auto& item:snap.items)
        rows.push_back(item_view(item.id,item.definition_id,item.quantity,NAUTILUS_BAG_ITEM,-1,item.slot_index));
    return rows;
}

uint32_t InventorySystem::warehouse_used_slots(uint64_t building_id) const{
    return static_cast<uint32_t>(warehouse_snapshot(building_id).items.size());
}

std::vector<StoredItem> InventorySystem::capture_warehouse(uint64_t building_id) const{
    std::vector<StoredItem> saved;
    auto snap=warehouse_snapshot(building_id);
    saved.reserve(snap.items.size());
    for(auto& row:snap.items)
        saved.push_back({std::move(row.definition_id),row.quantity,row.slot_index,row.id});
    return saved;
}

bool InventorySystem::restore_warehouse(const SavedFacility& facility,const WarehouseDefinition& storage,uint32_t level){
    if(facility.items.empty()||facility.items.size()>storage.capacity(level)||warehouse_bags_.contains(facility.building_id))return false;
    const auto bag=ensure_warehouse(facility.building_id,storage,level);
    // 恢复目标是尚未发布的候选星球；严格校验物品定义、格号、堆叠和重量。
    for(const auto& row:facility.items)
        if(inventory_.restore_at(bag,row.item_id,row.definition_id,row.quantity,row.slot_index)!=E::none)return false;
    return true;
}

nautilus_error InventorySystem::transfer_warehouse(ActorId actor,uint64_t building_id,bool deposit,uint64_t id,uint32_t quantity,const WarehouseDefinition& storage,uint32_t level){
    if(!id||!quantity)return NAUTILUS_INVALID_ARGUMENT;
    const auto warehouse=warehouse_bags_.find(building_id);
    if(!deposit&&warehouse==warehouse_bags_.end())return NAUTILUS_INVALID_ARGUMENT;
    const auto bags=bags_for(actor);
    if(bags.empty())return NAUTILUS_DENIED;
    const auto sources=deposit?std::vector<uint64_t>(bags.begin(),bags.end()):std::vector<uint64_t>{warehouse->second};
    for(const auto source:sources){
        const auto snap=inventory_.get_snapshot(source);
        if(!snap)throw std::logic_error("读取物品来源失败");
        const auto item=std::find_if(snap.value.items.begin(),snap.value.items.end(),[id](const auto& row){return row.id==id;});
        if(item==snap.value.items.end())continue;
        if(quantity>item->quantity)return NAUTILUS_NO_MATERIALS;
        const auto targets=deposit?std::vector<uint64_t>{ensure_warehouse(building_id,storage,level)}:preferred_bags(actor,item->definition_id);
        for(const auto target:targets){
            E error;
            if(gear_index(item->definition_id)>=0){
                // 装备必须转移完整的原实例，以便取回后仍可绑定快捷栏。
                error=inventory_.transfer(source,target,item->id,quantity).error;
            }else{
                // 同一确切源实例与目标合并在底层事务中一次提交。
                error=inventory_.transfer_stack(source,target,id,quantity);
            }
            if(error==E::none){changed(actor,deposit?"deposit":"withdraw",item->definition_id,id,quantity);return NAUTILUS_OK;}
            if(error!=E::slots_full&&error!=E::weight_limit)return NAUTILUS_DENIED;
        }
        return NAUTILUS_NO_SPACE;
    }
    return NAUTILUS_INVALID_ARGUMENT;
}

nautilus_error PlayerAssetsSystem::transfer_warehouse(ActorId actor,uint64_t building_id,bool deposit,uint64_t id,uint32_t quantity,const WarehouseDefinition& storage,uint32_t level){
    const auto index=actors_.index_of(actor);
    if(!index)return NAUTILUS_DENIED;
    auto& player=actors_[*index];
    const auto result=inventory_system_.transfer_warehouse(actor,building_id,deposit,id,quantity,storage,level);
    if(result==NAUTILUS_OK&&deposit){
        // 已穿戴装备不在玩家背包中；存走的候选装备不应继续被快捷键或换装请求引用。
        std::replace(player.quickslots().begin(),player.quickslots().end(),id,uint64_t{0});
        if(player.pending_item==id)player.pending_item=0;
    }
    return result;
}

nautilus_error PlayerAssetsSystem::use_healing_pill(const ActorRuntime& player){
    const auto snapshot=characters_.get_snapshot(player.id);
    if(!player.character||!snapshot)return NAUTILUS_DENIED;
    const auto& state=snapshot.value;
    if(state.resources.at("health")<=0||player.mode==NAUTILUS_REST)return NAUTILUS_DENIED;
    if(state.resources.at("health")>=state.effective_attributes.at("max_health"))return NAUTILUS_FULL_HEALTH;
    if(!inventory_system_.consume_one(player.id,config_.home.healing_item))return NAUTILUS_NO_MATERIALS;
    if(!characters_.apply_resource_delta(player.id,"health",static_cast<float>(config_.home.healing_hp)))
        throw std::logic_error("使用丹药时角色生命状态无效");
    return NAUTILUS_OK;
}
}
