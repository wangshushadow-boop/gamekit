#include "nautilus/systems/world_system.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <unordered_set>

namespace nautilus {
namespace {
uint64_t unix_ms(){
    using namespace std::chrono;
    const auto ms=duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
    return static_cast<uint64_t>(std::max<int64_t>(ms,0));
}
bool is_facility(uint32_t kind){
    return kind==NAUTILUS_WAREHOUSE||kind==NAUTILUS_FARMLAND||kind==NAUTILUS_FURNACE;
}
}

const nautilus_building* WorldSystem::reachable_facility(const ActorRuntime& player,uint64_t id) const{
    const nautilus_building* nearest=nullptr;
    double nearest_gap=config_.reach;
    // 交互距离从设施边缘计算，避免大体积设施因角色碰撞半径而无法交互。
    for(const auto& building:buildings()){
        if(!is_facility(building.kind)||(id&&id!=building.id))continue;
        const double gap=distance(player.pose.p,building.p)-building_radius(building.kind);
        if(gap<=nearest_gap){nearest=&building;nearest_gap=gap;}
    }
    return nearest;
}

nautilus_error WorldSystem::facility_state(const ActorRuntime& player,uint64_t id,nautilus_facility_state& out) const{
    out={};
    if(!may_manage(player))return NAUTILUS_DENIED;
    const auto* building=reachable_facility(player,id);
    if(!building)return NAUTILUS_OUT_OF_REACH;
    out.building_id=building->id;
    out.kind=building->kind;
    if(building->kind==NAUTILUS_WAREHOUSE){
        out.capacity=config_.home.warehouse_slots;
        out.item_count=assets_.warehouse_used_slots(building->id);
    }else if(const auto task=facility_deadlines_.find(building->id);task!=facility_deadlines_.end()){
        const uint64_t now=unix_ms();
        out.remaining_ms=task->second>now?task->second-now:0;
        out.phase=out.remaining_ms?NAUTILUS_FACILITY_RUNNING:NAUTILUS_FACILITY_READY;
    }
    return NAUTILUS_OK;
}

nautilus_error WorldSystem::warehouse_items(const ActorRuntime& player,uint64_t id,std::vector<nautilus_player_item>& out) const{
    if(!may_manage(player))return NAUTILUS_DENIED;
    const auto* building=reachable_facility(player,id);
    if(!building)return NAUTILUS_OUT_OF_REACH;
    if(building->kind!=NAUTILUS_WAREHOUSE)return NAUTILUS_DENIED;
    out=assets_.warehouse_items(building->id);
    return NAUTILUS_OK;
}

nautilus_error WorldSystem::facility_action(const ActorRuntime& player,uint64_t id,uint32_t operation,uint64_t item_id,uint32_t quantity){
    if(operation==NAUTILUS_USE_PILL)return id?NAUTILUS_INVALID_ARGUMENT:assets_.use_healing_pill(player);
    if(!id)return NAUTILUS_INVALID_ARGUMENT;
    if(player.mode==NAUTILUS_REST)return NAUTILUS_DENIED;
    if(!may_manage(player))return NAUTILUS_DENIED;
    const auto* building=reachable_facility(player,id);
    if(!building)return NAUTILUS_OUT_OF_REACH;
    if(operation==NAUTILUS_DEPOSIT||operation==NAUTILUS_WITHDRAW){
        if(building->kind!=NAUTILUS_WAREHOUSE)return NAUTILUS_DENIED;
        return assets_.transfer_warehouse(player.id,id,operation==NAUTILUS_DEPOSIT,item_id,quantity);
    }

    const bool farm=building->kind==NAUTILUS_FARMLAND;
    if(!farm&&building->kind!=NAUTILUS_FURNACE)return NAUTILUS_DENIED;
    const auto& crop=config_.home.crop;
    const auto& recipe=config_.home.recipe;
    if(operation==(farm?NAUTILUS_SOW:NAUTILUS_BREW)){
        const auto duration=static_cast<uint64_t>(std::ceil((farm?crop.growth_s:recipe.duration_s)*1000.));
        // 先保留任务节点，扣料失败就撤销；因此材料和任务同时生效。
        auto [task,inserted]=facility_deadlines_.emplace(id,unix_ms()+duration);
        if(!inserted)return NAUTILUS_FACILITY_BUSY;
        try{
            if(assets_.take_item(player.id,farm?crop.seed_item:recipe.input_item,farm?1:recipe.input_count))return NAUTILUS_OK;
        }catch(...){
            facility_deadlines_.erase(task);
            throw;
        }
        facility_deadlines_.erase(task);
        return NAUTILUS_NO_MATERIALS;
    }
    if(operation!=(farm?NAUTILUS_HARVEST:NAUTILUS_CLAIM))return NAUTILUS_DENIED;
    const auto task=facility_deadlines_.find(id);
    if(task==facility_deadlines_.end()||task->second>unix_ms())return NAUTILUS_NOT_READY;
    // 满包时保留已完成的任务。成功交付后删除，重复操作不能多领。
    if(assets_.give(player.id,farm?crop.output_item:recipe.output_item,farm?crop.output_count:recipe.output_count)
        !=gamekit::inventory::InventoryError::none)return NAUTILUS_NO_SPACE;
    facility_deadlines_.erase(task);
    return NAUTILUS_OK;
}

bool WorldSystem::facility_occupied(uint64_t id) const{
    return facility_deadlines_.contains(id)||assets_.warehouse_used_slots(id)!=0;
}
void WorldSystem::erase_facility(uint64_t id){
    assets_.erase_warehouse(id);
    facility_deadlines_.erase(id);
}

void WorldSystem::capture_facilities(PlanetProgress& out) const{
    out.facilities.clear();
    for(const auto& building:buildings()){
        SavedFacility row{};
        row.building_id=building.id;
        if(building.kind==NAUTILUS_WAREHOUSE){
            row.items=assets_.capture_warehouse(building.id);
            if(row.items.empty())continue;
        }else{
            const auto task=facility_deadlines_.find(building.id);
            if(task==facility_deadlines_.end())continue;
            row.task_id=building.kind==NAUTILUS_FARMLAND?config_.home.crop.output_item:config_.home.recipe.output_item;
            row.ready_at_ms=task->second;
        }
        out.facilities.push_back(std::move(row));
    }
}

bool WorldSystem::restore_facilities(const PlanetProgress& world){
    if(world.facilities.size()>buildings().size())return false;
    std::unordered_set<uint64_t> seen;
    for(const auto& row:world.facilities){
        const auto& list=buildings();
        const auto building=std::find_if(list.begin(),list.end(),[&](const auto& b){return b.id==row.building_id;});
        if(building==list.end()||!is_facility(building->kind)||!seen.insert(row.building_id).second)return false;
        if(building->kind==NAUTILUS_WAREHOUSE){
            if(!row.task_id.empty()||row.ready_at_ms||!assets_.restore_warehouse(row))return false;
        }else{
            const auto& task=building->kind==NAUTILUS_FARMLAND?config_.home.crop.output_item:config_.home.recipe.output_item;
            if(!row.items.empty()||row.task_id!=task||!row.ready_at_ms||row.ready_at_ms>253402300799999ULL)return false;
            facility_deadlines_.emplace(row.building_id,row.ready_at_ms);
        }
    }
    return true;
}
}
