#include "nautilus/systems/world_system.hpp"
#include <algorithm>
#include <chrono>
#include <utility>
#include <unordered_set>

namespace nautilus {
namespace production=gamekit::production;
namespace {
uint64_t unix_ms(){
    using namespace std::chrono;
    const auto ms=duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
    return static_cast<uint64_t>(std::max<int64_t>(ms,0));
}
bool can_transfer(const BuildingDefinition& def,uint32_t rights,bool deposit){
    return def.warehouse&&acl::allows(rights,deposit?NAUTILUS_ASSET_DEPOSIT:NAUTILUS_ASSET_WITHDRAW);
}
bool is_facility(const HomeCatalog& catalog,uint32_t kind){
    const auto* def=catalog.building(kind);
    return def&&def->capability()!=FacilityCapability::none;
}
}

const nautilus_building* WorldSystem::reachable_facility(const ActorRuntime& player,uint64_t id)const{
    if(id){const auto* b=construction_.reachable_building(player,id);return b&&is_facility(config_.home,b->kind)?b:nullptr;}
    const nautilus_building* nearest=nullptr;double gap=config_.reach;
    for(const auto& b:buildings())if(is_facility(config_.home,b.kind)&&construction_.reachable_building(player,b.id)){
        const auto d=distance(player.pose.p,b.p)-building_radius(b.kind);
        if(d<=gap){nearest=&b;gap=d;}
    }
    return nearest;
}
namespace {
uint32_t phase_code(production::JobState state){
    using enum production::JobState;
    switch(state){
        case queued:return NAUTILUS_FACILITY_QUEUED;
        case running:return NAUTILUS_FACILITY_RUNNING;
        case ready:return NAUTILUS_FACILITY_READY;
        case claimed:return NAUTILUS_FACILITY_CLAIMED;
        case cancelled:return NAUTILUS_FACILITY_CANCELLED;
    }
    return NAUTILUS_FACILITY_IDLE;
}
bool can_claim(const production::ProductionJob& job,uint64_t player,uint32_t rights,bool collective){
    return acl::allows(rights,NAUTILUS_ASSET_CLAIM)&&(collective||job.initiator==player);
}
nautilus_production_job job_view(const production::ProductionJob& job,uint64_t now,uint64_t player,uint32_t rights,bool collective){
    const auto phase=phase_code(job.state(now));
    return {job.job_id,job.initiator,job.started_at_ms,job.ready_at_ms(),job.revision,phase,job.plan.outputs.front().quantity,
        uint32_t(phase==NAUTILUS_FACILITY_READY&&can_claim(job,player,rights,collective)),
        uint32_t(phase!=NAUTILUS_FACILITY_READY&&job.initiator==player)};
}
}
bool WorldSystem::collective_output(uint64_t id)const{
    // 有任务时禁止更改设施归属，队列中的所有成品共用同一领取规则。
    return construction_.access(id)->scope!=acl::AccessScope::private_access;
}
nautilus_error WorldSystem::building_access(const ActorRuntime& player,uint64_t id,nautilus_asset_access& out,BuildingActions* actions)const{
    out={};if(!player.acting_player_id())return NAUTILUS_DENIED;
    const auto* b=construction_.reachable_building(player,id);if(!id||!b)return NAUTILUS_OUT_OF_REACH;
    const auto* a=construction_.access(id);if(!a)return NAUTILUS_INVALID_ARGUMENT;
    const auto& def=*config_.home.building(b->kind);
    const auto rights=permissions(player,id);
    out={a->owner,a->revision,a->organization,static_cast<uint32_t>(a->scope),rights,building_level(id),def.max_level};
    if(actions){
        construction_.describe_actions(player,*b,rights,*actions);
        actions->deposit=can_transfer(def,rights,true);
        actions->withdraw=can_transfer(def,rights,false)&&assets_.warehouse_used_slots(id)>0;
        actions->start_job=start_job_status(player,id,def,rights)==NAUTILUS_OK;
    }
    return NAUTILUS_OK;
}
nautilus_error WorldSystem::production_jobs(const ActorRuntime& player,uint64_t id,std::vector<nautilus_production_job>& out)const{
    out.clear();if(!player.acting_player_id())return NAUTILUS_DENIED;
    const auto* building=reachable_facility(player,id);if(!building)return NAUTILUS_OUT_OF_REACH;
    const auto rights=permissions(player,building->id);
    if(!acl::allows(rights,NAUTILUS_ASSET_VIEW)||!config_.home.building(building->kind)->production)return NAUTILUS_DENIED;
    if(const auto it=production_queues_.find(building->id);it!=production_queues_.end()){
        const auto now=unix_ms();out.reserve(it->second.size());
        const bool collective=collective_output(building->id);
        for(const auto& job:it->second.jobs())out.push_back(job_view(job,now,player.acting_player_id(),rights,collective));
    }
    return NAUTILUS_OK;
}
nautilus_error WorldSystem::facility_state(const ActorRuntime& player,uint64_t id,nautilus_facility_state& out)const{
    out={};if(!player.acting_player_id())return NAUTILUS_DENIED;
    const auto* building=reachable_facility(player,id);if(!building)return NAUTILUS_OUT_OF_REACH;
    const auto rights=permissions(player,building->id);
    if(!acl::allows(rights,NAUTILUS_ASSET_VIEW))return NAUTILUS_DENIED;
    const auto& def=*config_.home.building(building->kind);
    out.building_id=building->id;out.kind=building->kind;out.capability=static_cast<uint32_t>(def.capability());
    if(def.warehouse){
        out.capacity=def.warehouse->capacity(building_level(building->id));out.item_count=assets_.warehouse_used_slots(building->id);
    }else{
        out.job_capacity=def.production->capacity(building_level(building->id));
        const auto it=production_queues_.find(building->id);
        if(it!=production_queues_.end()&&it->second.size()){
            out.job_count=static_cast<uint32_t>(it->second.size());
            const auto now=unix_ms();
            const auto& job=it->second.jobs().front();const auto view=job_view(job,now,player.acting_player_id(),rights,collective_output(building->id));
            out.remaining_ms=job.remaining_ms(now);out.phase=view.phase;
            out.job_id=view.job_id;out.initiator=view.initiator;out.ready_at_ms=view.ready_at_ms;
            out.output_count=view.output_count;out.claimable=view.claimable;out.cancellable=view.cancellable;
        }
    }
    return NAUTILUS_OK;
}
nautilus_error WorldSystem::warehouse_items(const ActorRuntime& player,uint64_t id,std::vector<nautilus_player_item>& out)const{
    out.clear();if(!player.acting_player_id())return NAUTILUS_DENIED;
    const auto* building=reachable_facility(player,id);
    if(!building)return NAUTILUS_OUT_OF_REACH;
    if(!config_.home.building(building->kind)->warehouse||!acl::allows(permissions(player,building->id),NAUTILUS_ASSET_VIEW))return NAUTILUS_DENIED;
    out=assets_.warehouse_items(building->id);return NAUTILUS_OK;
}
nautilus_error WorldSystem::start_job_status(const ActorRuntime& player,uint64_t id,const BuildingDefinition& def,uint32_t rights)const{
    constexpr auto required=NAUTILUS_ASSET_VIEW|NAUTILUS_ASSET_USE|NAUTILUS_ASSET_CLAIM;
    if(!def.production||!acl::allows(rights,required))return NAUTILUS_DENIED;
    if(!next_job_id_||next_job_id_>=9007199254740991ULL)return NAUTILUS_NO_SPACE;
    const auto existing=production_queues_.find(id);
    if(existing!=production_queues_.end()&&existing->second.full(def.production->capacity(building_level(id))))return NAUTILUS_FACILITY_BUSY;
    const auto& input=def.production->recipe.inputs.front();
    return assets_.owned_count(player.id,input.item)>=input.quantity?NAUTILUS_OK:NAUTILUS_NO_MATERIALS;
}
nautilus_error WorldSystem::facility_action(const ActorRuntime& player,uint64_t id,uint32_t operation,uint64_t item_id,uint32_t quantity){
    if(!player.acting_player_id())return NAUTILUS_DENIED;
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
    const auto now=unix_ms();
    const auto initiator=player.acting_player_id();
    if(operation==NAUTILUS_START_JOB){
        if(item_id||quantity)return NAUTILUS_INVALID_ARGUMENT;
        const auto status=start_job_status(player,id,def,rights);
        if(status!=NAUTILUS_OK)return status;
        const auto level=building_level(id);
        const auto plan=production::make_plan(def.production->recipe,1,def.production->speed(level));
        if(!plan)return NAUTILUS_INVALID_ARGUMENT;
        auto [entry,inserted]=production_queues_.try_emplace(id);
        auto& queue=entry->second;
        try{
            const auto pending=queue.prepare_start(next_job_id_,plan.value,now,def.production->capacity(level),initiator);
            if(!pending||pending.value.job().ready_at_ms()>253402300799999ULL){
                if(inserted)production_queues_.erase(entry);
                return NAUTILUS_FACILITY_BUSY;
            }
            const auto& input=pending.value.items().front();
            // 扣料和队列在同一个库存事务内提交，所有可能失败的分配都在提交前完成。
            if(assets_.take_item(player.id,input.item,input.quantity,[&]()noexcept{
                if(queue.commit(pending.value)!=production::Error::none)return false;
                ++next_job_id_;
                return true;
            }))return NAUTILUS_OK;
        }catch(...){
            if(inserted&&!queue.size())production_queues_.erase(entry);
            throw;
        }
        if(inserted)production_queues_.erase(entry);
        return NAUTILUS_NO_MATERIALS;
    }

    if(operation!=NAUTILUS_CANCEL_JOB&&operation!=NAUTILUS_CLAIM_JOB)return NAUTILUS_DENIED;
    if(!item_id||quantity)return NAUTILUS_INVALID_ARGUMENT;
    const auto entry=production_queues_.find(id);
    if(entry==production_queues_.end())return NAUTILUS_NOT_READY;
    auto& queue=entry->second;
    const auto* job=queue.get_job(item_id);
    if(!job)return NAUTILUS_STALE_REVISION;
    const bool cancel=operation==NAUTILUS_CANCEL_JOB;
    const bool collective=collective_output(id);
    if(cancel){
        if(job->initiator!=initiator)return NAUTILUS_DENIED;
    }else if(!can_claim(*job,initiator,rights,collective))return NAUTILUS_DENIED;

    const auto pending=cancel?queue.prepare_cancel(item_id,job->revision,now):queue.prepare_claim(item_id,job->revision,now);
    if(!pending)return pending.error==production::Error::overflow?NAUTILUS_STALE_REVISION:NAUTILUS_NOT_READY;
    const auto& change=pending.value;
    FacilityJobRecord record{change.job(),id,collective,now,initiator,phase_code(change.state())};
    if(production_history_.size()==production_history_.capacity())
        production_history_.reserve(production_history_.size()+std::max<size_t>(1,production_history_.size()));
    const auto& item=change.items().front();
    const auto result=assets_.give(player.id,item.item,item.quantity,[&]()noexcept{
        if(queue.commit(change)!=production::Error::none)return false;
        production_history_.push_back(std::move(record));
        if(!queue.size())production_queues_.erase(entry);
        return true;
    });
    return result==gamekit::inventory::InventoryError::none?NAUTILUS_OK:NAUTILUS_NO_SPACE;
}

bool WorldSystem::facility_occupied(uint64_t id)const{
    return production_queues_.contains(id)||assets_.warehouse_used_slots(id)!=0;
}
bool WorldSystem::has_private_job(uint64_t id,uint64_t member)const{
    const auto it=production_queues_.find(id);
    return it!=production_queues_.end()&&!collective_output(id)&&
        std::ranges::any_of(it->second.jobs(),[member](const auto& job){return job.initiator==member;});
}

void WorldSystem::capture_facilities(PlanetProgress& out)const{
    out.facilities.clear();out.next_job_id=next_job_id_;out.production_history=production_history_;
    for(const auto& building:buildings()){
        SavedFacility row;row.building_id=building.id;
        if(config_.home.building(building.kind)->warehouse){
            row.items=assets_.capture_warehouse(building.id);
            if(row.items.empty())continue;
        }else{
            const auto it=production_queues_.find(building.id);
            if(it==production_queues_.end())continue;
            const bool collective=collective_output(building.id);
            for(const auto& job:it->second.jobs())row.jobs.push_back({job,building.id,collective});
        }
        out.facilities.push_back(std::move(row));
    }
}

bool WorldSystem::restore_facilities(const PlanetProgress& world){
    if(!world.next_job_id||world.next_job_id>9007199254740991ULL||world.facilities.size()>buildings().size())return false;
    std::unordered_set<uint64_t> seen,jobs;
    auto valid_record=[&](const FacilityJobRecord& record){
        const auto& job=record.task;
        const auto& plan=job.plan;
        return record.building_id&&job.initiator&&job.valid()&&job.job_id<world.next_job_id&&
            jobs.insert(job.job_id).second&&job.started_at_ms&&job.ready_at_ms()<=253402300799999ULL&&
            plan.recipe_id.size()<64&&plan.inputs.size()==1&&plan.outputs.size()==1&&
            assets_.valid_item(plan.inputs.front().item)&&assets_.valid_item(plan.outputs.front().item);
    };
    decltype(production_queues_) queues;
    for(const auto& row:world.facilities){
        const auto& list=buildings();
        const auto b=std::find_if(list.begin(),list.end(),[&](const auto& x){return x.id==row.building_id;});
        if(b==list.end()||!is_facility(config_.home,b->kind)||!seen.insert(row.building_id).second)return false;
        const auto& def=*config_.home.building(b->kind);
        if(def.warehouse){
            if(!row.jobs.empty()||!assets_.restore_warehouse(row,*def.warehouse,building_level(b->id)))return false;
            continue;
        }
        if(row.jobs.empty()||!row.items.empty())return false;
        production::ProductionSnapshot snapshot;
        // 星球统一分配任务编号，已领取或取消的任务也占用编号。
        snapshot.last_id=world.next_job_id-1;
        for(const auto& record:row.jobs){
            if(!valid_record(record)||record.terminal||record.closed_at_ms||record.recipient||record.building_id!=b->id||
                record.task.plan.recipe_id!=def.production->recipe.id||record.collective_output!=collective_output(b->id))return false;
            snapshot.jobs.push_back(record.task);
        }
        if(!queues[b->id].restore(snapshot,def.production->capacity(building_level(b->id))))return false;
    }
    for(const auto& record:world.production_history){
        if(!valid_record(record)||!record.recipient||!record.closed_at_ms)return false;
        const bool ready=record.task.state(record.closed_at_ms)==production::JobState::ready;
        if(record.terminal==NAUTILUS_FACILITY_CLAIMED){
            if(!ready||(!record.collective_output&&record.recipient!=record.task.initiator))return false;
        }else if(record.terminal!=NAUTILUS_FACILITY_CANCELLED||ready||record.recipient!=record.task.initiator)return false;
    }
    auto history=world.production_history;
    production_queues_.swap(queues);
    production_history_.swap(history);
    next_job_id_=world.next_job_id;
    return true;
}
}
