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
bool can_transfer(const BuildingDefinition& def,uint32_t rights,bool deposit){
    return def.warehouse&&(rights&(deposit?NAUTILUS_ASSET_DEPOSIT:NAUTILUS_ASSET_WITHDRAW));
}
bool is_facility(const HomeCatalog& catalog,uint32_t kind){
    const auto* def=catalog.building(kind);
    return def&&def->capability()!=FacilityCapability::none;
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
    if(id){const auto* b=reachable_building(player,id);return b&&is_facility(config_.home,b->kind)?b:nullptr;}
    const nautilus_building* nearest=nullptr;double gap=config_.reach;
    for(const auto& b:buildings())if(is_facility(config_.home,b.kind)&&reachable_building(player,b.id)){
        const auto d=distance(player.pose.p,b.p)-building_radius(b.kind);
        if(d<=gap){nearest=&b;gap=d;}
    }
    return nearest;
}
namespace {
nautilus_production_job job_view(const ProductionJob& job,uint64_t now,uint64_t player,uint32_t rights){
    const auto phase=job.phase(now);
    return {job.job_id,job.initiator,job.started_at_ms,job.ready_at_ms,job.revision,phase,job.output_count,
        uint32_t(phase==NAUTILUS_FACILITY_READY&&(rights&NAUTILUS_ASSET_CLAIM)&&(job.collective_output||job.initiator==player)),
        uint32_t((phase==NAUTILUS_FACILITY_QUEUED||phase==NAUTILUS_FACILITY_RUNNING)&&job.initiator==player)};
}
void reschedule(std::vector<ProductionJob>& queue,uint64_t now)noexcept{
    auto next=now;
    for(auto& job:queue){
        if(job.started_at_ms>now){
            const auto duration=job.ready_at_ms-job.started_at_ms;
            if(job.started_at_ms!=next){job.started_at_ms=next;job.ready_at_ms=next+duration;++job.revision;}
        }
        next=std::max(next,job.ready_at_ms);
    }
}
}
nautilus_error WorldSystem::building_access(const ActorRuntime& player,uint64_t id,nautilus_asset_access& out,BuildingActions* actions)const{
    out={};if(!principal(player))return NAUTILUS_DENIED;
    const auto* b=reachable_building(player,id);if(!id||!b)return NAUTILUS_OUT_OF_REACH;
    const auto* a=construction_.access(id);if(!a)return NAUTILUS_INVALID_ARGUMENT;
    const auto& def=*config_.home.building(b->kind);
    const auto rights=permissions(player,*a);
    out={a->owner,a->revision,a->organization,a->scope,rights,a->level,def.max_level};
    if(actions){
        construction_actions(player,*b,*a,rights,*actions);
        actions->deposit=can_transfer(def,rights,true);
        actions->withdraw=can_transfer(def,rights,false)&&assets_.warehouse_used_slots(id)>0;
        actions->start_job=start_job_status(player,id,def,rights)==NAUTILUS_OK;
    }
    return NAUTILUS_OK;
}
nautilus_error WorldSystem::production_jobs(const ActorRuntime& player,uint64_t id,std::vector<nautilus_production_job>& out)const{
    out.clear();if(!principal(player))return NAUTILUS_DENIED;
    const auto* building=reachable_facility(player,id);if(!building)return NAUTILUS_OUT_OF_REACH;
    const auto rights=permissions(player,building->id);
    if(!(rights&NAUTILUS_ASSET_VIEW)||!config_.home.building(building->kind)->production)return NAUTILUS_DENIED;
    if(const auto it=production_jobs_.find(building->id);it!=production_jobs_.end()){
        const auto now=unix_ms();out.reserve(it->second.size());
        for(const auto& job:it->second)out.push_back(job_view(job,now,principal(player),rights));
    }
    return NAUTILUS_OK;
}
nautilus_error WorldSystem::facility_state(const ActorRuntime& player,uint64_t id,nautilus_facility_state& out)const{
    out={};if(!principal(player))return NAUTILUS_DENIED;
    const auto* building=reachable_facility(player,id);if(!building)return NAUTILUS_OUT_OF_REACH;
    const auto rights=permissions(player,building->id);
    if(!(rights&NAUTILUS_ASSET_VIEW))return NAUTILUS_DENIED;
    const auto& def=*config_.home.building(building->kind);
    out.building_id=building->id;out.kind=building->kind;out.capability=static_cast<uint32_t>(def.capability());
    if(def.warehouse){
        out.capacity=def.warehouse->capacity(building_level(building->id));out.item_count=assets_.warehouse_used_slots(building->id);
    }else{
        out.job_capacity=def.production->capacity(building_level(building->id));
        const auto it=production_jobs_.find(building->id);
        if(it!=production_jobs_.end()&&!it->second.empty()){
            out.job_count=static_cast<uint32_t>(it->second.size());
            const auto now=unix_ms();
            const auto& job=it->second.front();const auto view=job_view(job,now,principal(player),rights);
            out.remaining_ms=job.ready(now)?0:job.ready_at_ms-now;out.phase=view.phase;
            out.job_id=view.job_id;out.initiator=view.initiator;out.ready_at_ms=view.ready_at_ms;
            out.output_count=view.output_count;out.claimable=view.claimable;out.cancellable=view.cancellable;
        }
    }
    return NAUTILUS_OK;
}
nautilus_error WorldSystem::warehouse_items(const ActorRuntime& player,uint64_t id,std::vector<nautilus_player_item>& out)const{
    out.clear();if(!principal(player))return NAUTILUS_DENIED;
    const auto* building=reachable_facility(player,id);
    if(!building)return NAUTILUS_OUT_OF_REACH;
    if(!config_.home.building(building->kind)->warehouse||!(permissions(player,building->id)&NAUTILUS_ASSET_VIEW))return NAUTILUS_DENIED;
    out=assets_.warehouse_items(building->id);return NAUTILUS_OK;
}
nautilus_error WorldSystem::start_job_status(const ActorRuntime& player,uint64_t id,const BuildingDefinition& def,uint32_t rights)const{
    constexpr auto required=NAUTILUS_ASSET_VIEW|NAUTILUS_ASSET_USE|NAUTILUS_ASSET_CLAIM;
    if(!def.production||(rights&required)!=required)return NAUTILUS_DENIED;
    if(!next_job_id_||next_job_id_>=9007199254740991ULL)return NAUTILUS_NO_SPACE;
    const auto existing=production_jobs_.find(id);
    if(existing!=production_jobs_.end()&&existing->second.size()>=def.production->capacity(building_level(id)))return NAUTILUS_FACILITY_BUSY;
    const auto& recipe=def.production->recipe;
    return assets_.owned_count(player.id,recipe.input_item)>=recipe.input_count?NAUTILUS_OK:NAUTILUS_NO_MATERIALS;
}
nautilus_error WorldSystem::facility_action(const ActorRuntime& player,uint64_t id,uint32_t operation,uint64_t item_id,uint32_t quantity){
    if(!principal(player))return NAUTILUS_DENIED;
    if(operation==NAUTILUS_USE_PILL)return id||item_id||quantity?NAUTILUS_INVALID_ARGUMENT:assets_.use_healing_pill(player);
    if(!id)return NAUTILUS_INVALID_ARGUMENT;
    const auto* building=reachable_facility(player,id);if(!building)return NAUTILUS_OUT_OF_REACH;
    const auto rights=permissions(player,id);
    const auto& def=*config_.home.building(building->kind);
    if(operation==NAUTILUS_DEPOSIT||operation==NAUTILUS_WITHDRAW){
        if(!can_transfer(def,rights,operation==NAUTILUS_DEPOSIT))return NAUTILUS_DENIED;
        return assets_.transfer_warehouse(player.id,id,operation==NAUTILUS_DEPOSIT,item_id,quantity,*def.warehouse,building_level(id));
    }
    if(!def.production)return NAUTILUS_DENIED;
    const auto& production=*def.production;const auto& recipe=production.recipe;
    const auto now=unix_ms();
    if(operation==NAUTILUS_START_JOB){
        if(item_id||quantity)return NAUTILUS_INVALID_ARGUMENT;
        const auto status=start_job_status(player,id,def,rights);
        if(status!=NAUTILUS_OK)return status;
        const auto level=building_level(id);
        const auto duration=std::max<uint64_t>(1,static_cast<uint64_t>(std::ceil(recipe.duration_s*1000./production.speed(level))));
        const auto existing=production_jobs_.find(id);
        const auto start=existing==production_jobs_.end()||existing->second.empty()?now:std::max(now,existing->second.back().ready_at_ms);
        ProductionJob job;
        job.job_id=next_job_id_;job.building_id=id;job.initiator=principal(player);job.started_at_ms=start;job.ready_at_ms=start+duration;
        job.recipe_id=recipe.id;job.input_item=recipe.input_item;job.output_item=recipe.output_item;
        job.input_count=recipe.input_count;job.output_count=recipe.output_count;
        job.collective_output=construction_.access(id)->scope!=NAUTILUS_ASSET_PRIVATE;
        // 所有分配先完成，再原子扣料并提交队列；没有失败补偿路径。
        auto [entry,inserted]=production_jobs_.try_emplace(id);
        auto& queue=entry->second;
        try{queue.reserve(queue.size()+1);
            if(!assets_.take_item(player.id,job.input_item,job.input_count)){
                if(inserted)production_jobs_.erase(entry);return NAUTILUS_NO_MATERIALS;
            }
        }catch(...){if(inserted)production_jobs_.erase(entry);throw;}
        queue.push_back(std::move(job));++next_job_id_;return NAUTILUS_OK;
    }
    if(operation!=NAUTILUS_CANCEL_JOB&&operation!=NAUTILUS_CLAIM_JOB)return NAUTILUS_DENIED;
    if(!item_id||quantity)return NAUTILUS_INVALID_ARGUMENT;
    const auto entry=production_jobs_.find(id);if(entry==production_jobs_.end())return NAUTILUS_NOT_READY;
    auto& queue=entry->second;const auto task=std::find_if(queue.begin(),queue.end(),[&](const auto& job){return job.job_id==item_id;});
    if(task==queue.end())return NAUTILUS_STALE_REVISION;
    const bool cancel=operation==NAUTILUS_CANCEL_JOB;
    if(cancel){
        if(task->initiator!=principal(player))return NAUTILUS_DENIED;
        if(task->ready(now))return NAUTILUS_NOT_READY;
    }else{
        if(!(rights&NAUTILUS_ASSET_CLAIM)||(!task->collective_output&&task->initiator!=principal(player)))return NAUTILUS_DENIED;
        if(!task->ready(now))return NAUTILUS_NOT_READY;
    }
    // 终态审计记录在发放前预分配；失败时原任务和材料完全不变。
    if(production_history_.size()==production_history_.capacity())
        production_history_.reserve(production_history_.size()+std::max<size_t>(1,production_history_.size()));
    if(assets_.give(player.id,cancel?task->input_item:task->output_item,cancel?task->input_count:task->output_count)!=gamekit::inventory::InventoryError::none)return NAUTILUS_NO_SPACE;
    task->terminal=cancel?NAUTILUS_FACILITY_CANCELLED:NAUTILUS_FACILITY_CLAIMED;
    task->recipient=principal(player);task->closed_at_ms=now;++task->revision;
    production_history_.push_back(std::move(*task));queue.erase(task);
    if(queue.empty())production_jobs_.erase(entry);else if(cancel)reschedule(queue,now);
    return NAUTILUS_OK;
}
bool WorldSystem::facility_occupied(uint64_t id)const{
    return production_jobs_.contains(id)||assets_.warehouse_used_slots(id)!=0;
}
void WorldSystem::erase_facility(uint64_t id){
    if(production_jobs_.contains(id))throw std::logic_error("occupied facility");
    assets_.erase_warehouse(id);
}
void WorldSystem::capture_facilities(PlanetProgress& out)const{
    out.facilities.clear();out.next_job_id=next_job_id_;out.production_history=production_history_;
    for(const auto& building:buildings()){
        SavedFacility row;row.building_id=building.id;
        if(config_.home.building(building.kind)->warehouse){row.items=assets_.capture_warehouse(building.id);if(row.items.empty())continue;}
        else{const auto it=production_jobs_.find(building.id);if(it==production_jobs_.end())continue;row.jobs=it->second;}
        out.facilities.push_back(std::move(row));
    }
}
bool WorldSystem::restore_facilities(const PlanetProgress& world){
    if(!world.next_job_id||world.next_job_id>9007199254740991ULL||world.facilities.size()>buildings().size())return false;
    std::unordered_set<uint64_t> seen,jobs;
    auto valid_job=[&](const ProductionJob& job){
        return job.job_id&&job.job_id<world.next_job_id&&jobs.insert(job.job_id).second&&job.building_id&&job.initiator&&job.revision&&
            job.started_at_ms&&job.ready_at_ms>job.started_at_ms&&job.ready_at_ms<=253402300799999ULL&&
            !job.recipe_id.empty()&&job.recipe_id.size()<64&&job.input_count&&job.output_count&&
            assets_.valid_item(job.input_item)&&assets_.valid_item(job.output_item);
    };
    for(const auto& row:world.facilities){
        const auto& list=buildings();
        const auto b=std::find_if(list.begin(),list.end(),[&](const auto& x){return x.id==row.building_id;});
        if(b==list.end()||!is_facility(config_.home,b->kind)||!seen.insert(row.building_id).second)return false;
        const auto& def=*config_.home.building(b->kind);
        if(def.warehouse){
            if(!row.jobs.empty()||!assets_.restore_warehouse(row,*def.warehouse,building_level(b->id)))return false;
        }else{
            if(row.jobs.empty()||row.jobs.size()>def.production->capacity(building_level(b->id))||!row.items.empty())return false;
            uint64_t previous=0;
            for(const auto& job:row.jobs){
                if(!valid_job(job)||job.terminal||job.closed_at_ms||job.recipient||job.building_id!=b->id||job.started_at_ms<previous||
                    job.recipe_id!=def.production->recipe.id||
                    job.collective_output!=(construction_.access(b->id)->scope!=NAUTILUS_ASSET_PRIVATE))return false;
                previous=job.ready_at_ms;
            }
            production_jobs_.emplace(row.building_id,row.jobs);
        }
    }
    for(const auto& job:world.production_history){
        if(!valid_job(job)||job.building_id>=world.next_building_id||!job.recipient||!job.closed_at_ms||
            (job.terminal==NAUTILUS_FACILITY_CLAIMED?job.closed_at_ms<job.ready_at_ms:
             job.terminal!=NAUTILUS_FACILITY_CANCELLED||job.closed_at_ms>=job.ready_at_ms||job.recipient!=job.initiator))return false;
    }
    production_history_=world.production_history;next_job_id_=world.next_job_id;return true;
}
}
