#include "nautilus/game_host.hpp"
#include "nautilus/core/timing.hpp"
#include "nautilus/world_services.hpp"

namespace nautilus {
using business::industry::production::Block;
std::optional<gamekit::production::ProductionJob> WorldServices::start_job(
    const InstanceBinding& who,uint64_t facility,uint64_t project,uint64_t tech,Block* reason){
    if(reason)*reason=Block::rejected;
    const auto* scene=managed_surface(who);
    const auto site=building(facility);
    if(!scene||!site||site->planet!=scene->planet_id()||site->owner!=who.player_id)return {};
    auto next=production_;
    const auto job=next.start(facility,who.character_id,host_.tick_*simulation_step_ms,construction_,
                              scene->movement_config().industry,research_,project,tech);
    if(!job)return {};
    std::vector<business::simulation::items::Material> inputs;
    for(const auto& item:job->plan.inputs)inputs.push_back({item.item,item.quantity});
    if(!host_.writable_character(who)->consume(who.character_id,inputs,[]{return true;})){
        if(reason)*reason=Block::materials;
        return {};
    }
    production_=std::move(next);
    if(reason)*reason=Block::none;
    ++checkpoint_revision_;
    return job;
}
bool WorldServices::advance_job(uint64_t facility,uint64_t period){
    // 在线入口只允许星主当前批准的班次，断线后改由代管或交接核销。
    const auto site=building(facility);
    if(!site||!host_.online_.contains(site->owner)||host_.directory_.owner(site->planet)!=site->owner)return false;
    const auto city=settlement(site->planet);
    if(!city||city->period!=period)return false;
    auto next=production_;
    if(!next.advance(facility,period,host_.tick_*simulation_step_ms,construction_,population_,supply_networks_))return false;
    // 停工同样推进结算游标，恢复供应时不能把断供时段当作生产时间。
    if(next.view(facility)->block==Block::none&&
       !supply_networks_.consume(facility,period,{1,0,1}))return false;
    production_=std::move(next);
    return true;
}
std::optional<WorldServices::Factory> WorldServices::jobs(uint64_t id)const{return production_.view(id);}
bool WorldServices::finish_job(const InstanceBinding& who,uint64_t facility,uint64_t job,uint64_t revision,
                               bool cancel,Block* reason){
    if(reason)*reason=Block::rejected;
    const auto* scene=managed_surface(who);
    const auto site=building(facility);
    if(!scene||!site||site->planet!=scene->planet_id())return false;
    auto next=production_;
    const auto result=next.finish(facility,who.character_id,job,revision,cancel);
    if(!result||result->size()!=1)return false;
    const auto& item=result->front();
    if(!host_.writable_character(who)->grant_item(who.character_id,item.item,item.quantity)){
        if(reason)*reason=Block::storage;
        return false;
    }
    production_=std::move(next);
    if(reason)*reason=Block::none;
    ++checkpoint_revision_;
    return true;
}
}
