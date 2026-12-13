#include "nautilus/game_host.hpp"
#include "nautilus/core/timing.hpp"
#include "nautilus/world_services.hpp"
#include <algorithm>

namespace nautilus {
std::optional<WorldServices::OfflineReport> WorldServices::offline_report(const InstanceBinding& who)const{
    if(!host_.current(who)||host_.directory_.character_owner(who.character_id)!=who.player_id)return {};
    return offline_.report(who.character_id,who.player_id,host_.tick_*simulation_step_ms);
}

bool WorldServices::authorize_care(const InstanceBinding& who,uint64_t planet,uint64_t agent,
                                  CareAction action,uint64_t expires_ms){
    return host_.writable_character(who)&&host_.directory_.owner(planet)==who.player_id&&
        host_.directory_.players().contains(agent)&&
        offline_.delegate(who.player_id,planet,agent,action,host_.tick_*simulation_step_ms,expires_ms);
}

bool WorldServices::manage_job(const InstanceBinding& who,uint64_t facility,uint64_t period){
    const auto site=building(facility);
    if(!site||!host_.writable_character(who)||host_.online_.contains(site->owner)||
       host_.directory_.owner(site->planet)!=site->owner||
       host_.directory_.mounts().at(who.address.instance_id).planet_id!=site->planet)return false;
    // 委托不可替代地表权限，代管人只能推动既有队列，不能领走成品。
    return offline_.allows(site->owner,site->planet,who.player_id,CareAction::production,
        host_.tick_*simulation_step_ms,access(site->owner,site->planet,Action::build).allowed,
        access(who.player_id,site->planet,Action::build).allowed)&&advance_job(facility,period);
}

bool WorldServices::catch_up(uint64_t character){
    const auto now=host_.tick_*simulation_step_ms;
    const auto interval=offline_.plan_catch_up(character,now);
    if(!interval)return true;
    const auto owner=host_.directory_.character_owner(character);
    auto lines=production_;
    auto grid=supply_networks_;
    std::vector<uint64_t> pending;
    uint64_t work=0,consumed=0;
    for(const auto& [planet,player]:host_.directory_.owners()){
        if(player!=owner)continue;
        const auto city=population_.view(planet);
        for(const auto& site:construction_.buildings(planet)){
            if(site.owner!=owner)continue;
            const auto before=lines.view(site.id);
            if(!before||before->jobs.empty())continue;
            // 仅结算已批准但未核销的班次。代管已完成的班次沿用原游标。
            const bool elapsed=before->now_ms<now&&interval->begin_ms<now&&
                before->jobs.back().ready_at_ms()>before->work_ms;
            if(elapsed&&city&&city->period>before->period){
                if(!lines.advance(site.id,city->period,now,construction_,population_,grid))return false;
                const auto after=lines.view(site.id);
                if(after->block==business::industry::production::Block::none){
                    if(!grid.consume(site.id,city->period,{1,0,1}))return false;
                    ++consumed;
                    // 队列可能还包含断连前尚未结算的在线工时，报告只统计离线重叠部分。
                    const auto start=std::max(before->now_ms,interval->begin_ms);
                    const auto end=before->now_ms+(after->work_ms-before->work_ms);
                    const auto delta=end>start?end-start:0;
                    if(delta>UINT64_MAX-work)return false;
                    work+=delta;
                }
            }else if(elapsed&&!lines.idle_until(site.id,now))return false;
            const auto state=lines.view(site.id);
            for(const auto& job:state->jobs)
                if(job.initiator==character&&job.state(state->work_ms)==gamekit::production::JobState::ready)
                    pending.push_back(job.job_id);
        }
    }
    if(!offline_.handoff(*interval,std::move(pending),work,consumed,consumed))return false;
    production_=std::move(lines);
    supply_networks_=std::move(grid);
    return true;
}
}
