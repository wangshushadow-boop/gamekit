#include "nautilus/game_host.hpp"
#include "nautilus/core/timing.hpp"
#include "nautilus/world_services.hpp"
#include <algorithm>

namespace nautilus {
namespace {
namespace offline=business::civilization::offline;
namespace industry=business::industry;

// 只登记从未完成转为已完成的作业，历史待领作业不重复计入本次收支。
bool settle(offline::Service& ledger,const offline::Interval& interval,uint64_t agent,
            industry::production::Service& lines,industry::supply_networks::Service& grid,
            const industry::construction::Service& buildings,const business::civilization::population::Service& city,
            uint64_t facility,uint64_t period,const WorldServices::Factory& before){
    if(!lines.advance(facility,period,interval.end_ms,buildings,city,grid))return false;
    const auto after=lines.view(facility);
    if(after->block!=industry::production::Block::none)return true;
    if(!grid.consume(facility,period,{1,0,1}))return false;
    // 本次推进可能包含断连前未结算的在线工时，报告仅计入离线部分。
    const auto start=std::max(before.now_ms,interval.begin_ms);
    const auto end=before.now_ms+(after->work_ms-before.work_ms);
    offline::Shift shift{facility,period,agent,end>start?end-start:0,{}};
    for(const auto& job:after->jobs){
        if(job.initiator==interval.character&&job.ready_at_ms()>before.work_ms&&job.ready_at_ms()<=after->work_ms)
            shift.completed.push_back({job.job_id,job.plan.inputs.front(),job.plan.outputs.front()});
    }
    return ledger.record(interval,std::move(shift));
}
}

std::optional<WorldServices::OfflineReport> WorldServices::offline_report(const InstanceBinding& who)const{
    if(!host_.current(who)||host_.directory_.character_owner(who.character_id)!=who.player_id)return {};
    return offline_.report(who.character_id,who.player_id,host_.tick_*simulation_step_ms);
}

std::vector<offline::Delegation> WorldServices::production_care(const InstanceBinding& who)const{
    const auto instance=who.address.instance_id;
    if(!host_.current(who)||host_.directory_.kind(instance)!=SceneKind::surface)return {};
    const auto planet=host_.directory_.mounts().at(instance).planet_id;
    const auto owner=host_.directory_.owner(planet);
    auto terms=offline_.active_delegations(owner,host_.tick_*simulation_step_ms);
    // 首次委托时可能尚无交接报告。访客只能看到自己收到的本星委托。
    std::erase_if(terms,[&](const auto& term){
        return term.planet!=planet||term.action!=CareAction::production||
            (who.player_id!=owner&&who.player_id!=term.agent);
    });
    return terms;
}

bool WorldServices::authorize_care(const InstanceBinding& who,uint64_t planet,uint64_t agent,
                                  CareAction action,uint64_t expires_ms){
    return host_.writable_character(who)&&host_.directory_.owner(planet)==who.player_id&&
        host_.directory_.players().contains(agent)&&
        offline_.delegate(who.player_id,planet,agent,action,host_.tick_*simulation_step_ms,expires_ms);
}

bool WorldServices::manage_job(const InstanceBinding& who,uint64_t facility,uint64_t period){
    const auto site=building(facility);
    const auto now=host_.tick_*simulation_step_ms;
    if(!site||!host_.writable_character(who)||host_.online_.contains(site->owner)||
       host_.directory_.owner(site->planet)!=site->owner||
       host_.directory_.kind(who.address.instance_id)!=SceneKind::surface||
       host_.directory_.mounts().at(who.address.instance_id).planet_id!=site->planet)return false;
    // 委托不可替代地表权限，代管人只能推动既有队列，不能领走成品。
    if(!offline_.allows(site->owner,site->planet,who.player_id,CareAction::production,now,
        access(site->owner,site->planet,Action::build).allowed,
        access(who.player_id,site->planet,Action::build).allowed))return false;
    const auto city=settlement(site->planet);
    const auto before=jobs(facility);
    if(!city||city->period!=period||!before)return false;
    const auto job=std::ranges::find_if(before->jobs,[&](const auto& j){return j.ready_at_ms()>before->work_ms;});
    if(job==before->jobs.end()||host_.directory_.character_owner(job->initiator)!=site->owner)return false;
    const auto interval=offline_.plan_catch_up(job->initiator,now);
    if(!interval||interval->begin_ms>=now)return false;
    auto lines=production_;
    auto grid=supply_networks_;
    if(!settle(offline_,*interval,who.player_id,lines,grid,construction_,population_,facility,period,*before))return false;
    production_=std::move(lines);
    supply_networks_=std::move(grid);
    return true;
}

bool WorldServices::catch_up(uint64_t character){
    const auto now=host_.tick_*simulation_step_ms;
    const auto interval=offline_.plan_catch_up(character,now);
    if(!interval)return true;
    const auto owner=host_.directory_.character_owner(character);
    auto lines=production_;
    auto grid=supply_networks_;
    std::vector<uint64_t> pending;
    auto ledger=offline_;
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
                if(!settle(ledger,*interval,0,lines,grid,construction_,population_,site.id,city->period,*before))
                    return false;
            }else if(elapsed&&!lines.idle_until(site.id,now))return false;
            const auto state=lines.view(site.id);
            for(const auto& job:state->jobs)
                if(job.initiator==character&&job.state(state->work_ms)==gamekit::production::JobState::ready)
                    pending.push_back(job.job_id);
        }
    }
    if(!ledger.handoff(*interval,std::move(pending)))return false;
    offline_=std::move(ledger);
    production_=std::move(lines);
    supply_networks_=std::move(grid);
    return true;
}
}
