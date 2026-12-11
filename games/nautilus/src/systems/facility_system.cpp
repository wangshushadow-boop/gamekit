#include "nautilus/systems/world_system.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <unordered_set>
#include <stdexcept>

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

const nautilus_building* WorldSystem::reachable_building(const ActorRuntime& player,uint64_t id)const{
    if(!principal(player))return nullptr;
    const nautilus_building* nearest=nullptr;double nearest_gap=config_.reach;
    for(const auto& building:buildings()){
        if(id&&id!=building.id)continue;
        const double gap=distance(player.pose.p,building.p)-building_radius(building.kind);
        if(gap<=nearest_gap){nearest=&building;nearest_gap=gap;}
    }
    return nearest;
}
const nautilus_building* WorldSystem::reachable_facility(const ActorRuntime& player,uint64_t id)const{
    if(id){const auto* b=reachable_building(player,id);return b&&is_facility(b->kind)?b:nullptr;}
    const nautilus_building* nearest=nullptr;double gap=config_.reach;
    for(const auto& b:buildings())if(is_facility(b.kind)&&reachable_building(player,b.id)){
        const auto d=distance(player.pose.p,b.p)-building_radius(b.kind);
        if(d<=gap){nearest=&b;gap=d;}
    }
    return nearest;
}
nautilus_error WorldSystem::building_access(const ActorRuntime& player,uint64_t id,nautilus_asset_access& out)const{
    out={};if(!principal(player))return NAUTILUS_DENIED;
    if(!id||!reachable_building(player,id))return NAUTILUS_OUT_OF_REACH;
    const auto* a=construction_.access(id);if(!a)return NAUTILUS_INVALID_ARGUMENT;
    // 所有访问者可以读取权限投影，但仓库内容/任务数据需要 VIEW。
    out={a->owner,a->revision,a->organization,a->scope,permissions(player,*a)};return NAUTILUS_OK;
}
nautilus_error WorldSystem::facility_state(const ActorRuntime& player,uint64_t id,nautilus_facility_state& out)const{
    out={};if(!principal(player))return NAUTILUS_DENIED;
    const auto* building=reachable_facility(player,id);if(!building)return NAUTILUS_OUT_OF_REACH;
    const auto rights=permissions(player,building->id);
    if(!(rights&NAUTILUS_ASSET_VIEW))return NAUTILUS_DENIED;
    out.building_id=building->id;out.kind=building->kind;
    if(building->kind==NAUTILUS_WAREHOUSE){
        out.capacity=config_.home.warehouse_slots;out.item_count=assets_.warehouse_used_slots(building->id);
    }else if(const auto it=production_jobs_.find(building->id);it!=production_jobs_.end()){
        const auto& job=it->second;const auto now=unix_ms();
        out.remaining_ms=job.ready(now)?0:job.ready_at_ms-now;
        out.phase=out.remaining_ms?NAUTILUS_FACILITY_RUNNING:NAUTILUS_FACILITY_READY;
        out.job_id=job.job_id;out.initiator=job.initiator;out.ready_at_ms=job.ready_at_ms;out.output_count=job.output_count;
        out.claimable=job.ready(now)&&(rights&NAUTILUS_ASSET_CLAIM)&&(job.public_output||job.initiator==principal(player));
        out.cancellable=!job.ready(now)&&job.initiator==principal(player);
    }
    return NAUTILUS_OK;
}
nautilus_error WorldSystem::warehouse_items(const ActorRuntime& player,uint64_t id,std::vector<nautilus_player_item>& out)const{
    out.clear();if(!principal(player))return NAUTILUS_DENIED;
    const auto* building=reachable_facility(player,id);
    if(!building)return NAUTILUS_OUT_OF_REACH;
    if(building->kind!=NAUTILUS_WAREHOUSE||!(permissions(player,building->id)&NAUTILUS_ASSET_VIEW))return NAUTILUS_DENIED;
    out=assets_.warehouse_items(building->id);return NAUTILUS_OK;
}
nautilus_error WorldSystem::facility_action(const ActorRuntime& player,uint64_t id,uint32_t operation,uint64_t item_id,uint32_t quantity){
    if(!principal(player))return NAUTILUS_DENIED;
    if(operation==NAUTILUS_USE_PILL)return id?NAUTILUS_INVALID_ARGUMENT:assets_.use_healing_pill(player);
    if(!id)return NAUTILUS_INVALID_ARGUMENT;
    const auto* building=reachable_facility(player,id);if(!building)return NAUTILUS_OUT_OF_REACH;
    const auto rights=permissions(player,id);
    if(operation==NAUTILUS_DEPOSIT||operation==NAUTILUS_WITHDRAW){
        const auto required=operation==NAUTILUS_DEPOSIT?NAUTILUS_ASSET_DEPOSIT:NAUTILUS_ASSET_WITHDRAW;
        if(building->kind!=NAUTILUS_WAREHOUSE||!(rights&required))return NAUTILUS_DENIED;
        return assets_.transfer_warehouse(player.id,id,operation==NAUTILUS_DEPOSIT,item_id,quantity);
    }
    const bool farm=building->kind==NAUTILUS_FARMLAND;
    if(!farm&&building->kind!=NAUTILUS_FURNACE)return NAUTILUS_DENIED;
    const auto& crop=config_.home.crop;const auto& recipe=config_.home.recipe;
    if(operation==(farm?NAUTILUS_SOW:NAUTILUS_BREW)){
        if((rights&(NAUTILUS_ASSET_VIEW|NAUTILUS_ASSET_USE|NAUTILUS_ASSET_CLAIM))!=(NAUTILUS_ASSET_VIEW|NAUTILUS_ASSET_USE|NAUTILUS_ASSET_CLAIM))return NAUTILUS_DENIED;
        if(!next_job_id_||next_job_id_>=9007199254740991ULL)return NAUTILUS_NO_SPACE;
        const auto duration=static_cast<uint64_t>(std::ceil((farm?crop.growth_s:recipe.duration_s)*1000.));
        const auto now=unix_ms();
        ProductionJob job{next_job_id_,principal(player),now,now+duration,1,
            farm?"farm_crop":"furnace_recipe",farm?crop.seed_item:recipe.input_item,
            farm?crop.output_item:recipe.output_item,farm?1u:recipe.input_count,farm?crop.output_count:recipe.output_count,
            construction_.access(id)->scope!=NAUTILUS_ASSET_PRIVATE};
        auto [task,inserted]=production_jobs_.emplace(id,std::move(job));
        if(!inserted)return NAUTILUS_FACILITY_BUSY;
        // 扣料清单在 InventorySystem 内预先校验；失败删除候选任务。
        try{
            if(assets_.take_item(player.id,task->second.input_item,task->second.input_count)){++next_job_id_;return NAUTILUS_OK;}
        }catch(...){production_jobs_.erase(task);throw;}
        production_jobs_.erase(task);return NAUTILUS_NO_MATERIALS;
    }
    if(operation==NAUTILUS_CANCEL_JOB){
        const auto task=production_jobs_.find(id);
        if(task==production_jobs_.end())return NAUTILUS_NOT_READY;
        const auto& job=task->second;
        if(job.job_id!=item_id)return NAUTILUS_STALE_REVISION;
        if(job.initiator!=principal(player))return NAUTILUS_DENIED;
        if(job.ready(unix_ms()))return NAUTILUS_NOT_READY;
        // 仅发起人可取消运行中任务，原材料完整归还；背包满时保留原任务。
        if(assets_.give(player.id,job.input_item,job.input_count)!=gamekit::inventory::InventoryError::none)return NAUTILUS_NO_SPACE;
        production_jobs_.erase(task);return NAUTILUS_OK;
    }
    if(operation!=(farm?NAUTILUS_HARVEST:NAUTILUS_CLAIM)||!(rights&NAUTILUS_ASSET_CLAIM))return NAUTILUS_DENIED;
    const auto task=production_jobs_.find(id);
    if(task==production_jobs_.end()||!task->second.ready(unix_ms()))return NAUTILUS_NOT_READY;
    const auto& job=task->second;
    if(!job.public_output&&job.initiator!=principal(player))return NAUTILUS_DENIED;
    // 客户端必须提交已观察到的任务实例；拒绝过期领取，不能消费后续任务。
    if(item_id!=job.job_id)return NAUTILUS_STALE_REVISION;
    if(assets_.give(player.id,job.output_item,job.output_count)!=gamekit::inventory::InventoryError::none)return NAUTILUS_NO_SPACE;
    production_jobs_.erase(task);return NAUTILUS_OK;
}
bool WorldSystem::facility_occupied(uint64_t id)const{
    return production_jobs_.contains(id)||assets_.warehouse_used_slots(id)!=0;
}
void WorldSystem::erase_facility(uint64_t id){
    if(production_jobs_.contains(id))throw std::logic_error("occupied facility");
    assets_.erase_warehouse(id);
}
void WorldSystem::capture_facilities(PlanetProgress& out)const{
    out.facilities.clear();out.next_job_id=next_job_id_;
    for(const auto& building:buildings()){
        SavedFacility row;row.building_id=building.id;
        if(building.kind==NAUTILUS_WAREHOUSE){row.items=assets_.capture_warehouse(building.id);if(row.items.empty())continue;}
        else{const auto it=production_jobs_.find(building.id);if(it==production_jobs_.end())continue;row.job=it->second;}
        out.facilities.push_back(std::move(row));
    }
}
bool WorldSystem::restore_facilities(const PlanetProgress& world){
    if(!world.next_job_id||world.next_job_id>9007199254740991ULL||world.facilities.size()>buildings().size())return false;
    std::unordered_set<uint64_t> seen,jobs;
    for(const auto& row:world.facilities){
        const auto& list=buildings();
        const auto b=std::find_if(list.begin(),list.end(),[&](const auto& x){return x.id==row.building_id;});
        if(b==list.end()||!is_facility(b->kind)||!seen.insert(row.building_id).second)return false;
        if(b->kind==NAUTILUS_WAREHOUSE){
            if(row.job||!assets_.restore_warehouse(row))return false;
        }else{
            if(!row.job||!row.items.empty())return false;
            const auto& job=*row.job;
            if(!job.job_id||job.job_id>=world.next_job_id||!jobs.insert(job.job_id).second||!job.initiator||!job.revision||
               !job.started_at_ms||job.ready_at_ms<job.started_at_ms||job.ready_at_ms>253402300799999ULL||
               job.recipe_id!=(b->kind==NAUTILUS_FARMLAND?"farm_crop":"furnace_recipe")||!job.input_count||!job.output_count||
               !assets_.valid_item(job.input_item)||!assets_.valid_item(job.output_item))return false;
            if(job.public_output!=(construction_.access(b->id)->scope!=NAUTILUS_ASSET_PRIVATE))return false;
            production_jobs_.emplace(row.building_id,job);
        }
    }
    next_job_id_=world.next_job_id;return true;
}
}
