#include "nautilus/business/civilization/offline.hpp"
#include <set>
#include <utility>
#include <yaml-cpp/yaml.h>

namespace nautilus::business::civilization::offline {

bool Service::disconnect(uint64_t character,uint64_t now_ms){
    if(!character)return false;
    auto& state=checkpoints_[character];
    const auto& last=state.report.interval;
    if(state.offline||last.end_ms>now_ms||last.generation==UINT64_MAX)return false;
    // 零时长重连仍有独立代次，上一轮计划不能关闭本轮离线区间。
    state={{{character,now_ms,now_ms,last.generation+1},{}},true};
    return true;
}

std::optional<Interval> Service::plan_catch_up(uint64_t character,uint64_t now_ms)const{
    const auto it=checkpoints_.find(character);
    if(it==checkpoints_.end()||!it->second.offline)return {};
    auto interval=it->second.report.interval;
    if(now_ms<interval.begin_ms)return {};
    interval.end_ms=now_ms;
    return interval;
}

bool Service::handoff(const Interval& interval,std::vector<uint64_t> pending_jobs,
                      uint64_t work_ms,uint64_t energy,uint64_t freight){
    if(plan_catch_up(interval.character,interval.end_ms)!=interval)return false;
    std::set<uint64_t> seen;
    for(auto job:pending_jobs)if(!job||!seen.insert(job).second)return false;
    checkpoints_.at(interval.character)={{interval,std::move(pending_jobs),work_ms,energy,freight},false};
    return true;
}

std::optional<OfflineReport> Service::report(uint64_t character,uint64_t owner,uint64_t now_ms)const{
    const auto it=checkpoints_.find(character);
    if(!owner||it==checkpoints_.end()||it->second.offline||it->second.report.interval.end_ms>now_ms)return {};
    auto result=it->second.report;
    for(const auto& [scope,term]:delegations_)
        if(scope.owner==owner&&term.active(now_ms))
            result.delegations.push_back({scope.planet,scope.agent,scope.action,term.expires_ms});
    return result;
}

bool Service::delegate(uint64_t owner,uint64_t planet,uint64_t agent,Action action,
                       uint64_t now_ms,uint64_t expires_ms){
    if(!owner||!planet||!agent||owner==agent||action>Action::disposal)return false;
    const Scope scope{owner,planet,agent,action};
    const auto it=delegations_.find(scope);
    if(it!=delegations_.end()&&now_ms<it->second.begin_ms)return false;
    if(!expires_ms)return delegations_.erase(scope)!=0;
    if(expires_ms<=now_ms)return false;
    delegations_[scope]={now_ms,expires_ms};
    return true;
}

bool Service::allows(uint64_t owner,uint64_t planet,uint64_t agent,Action action,uint64_t now_ms,
                     bool owner_allowed,bool agent_allowed)const{
    // 两方都须通过本次操作的实际权限检查，委托本身不授予资产权限。
    if(!owner_allowed||!agent_allowed)return false;
    const auto it=delegations_.find({owner,planet,agent,action});
    return it!=delegations_.end()&&it->second.active(now_ms);
}

void Service::forget_character(uint64_t character){checkpoints_.erase(character);}
void Service::forget_player(uint64_t player){
    std::erase_if(delegations_,[&](const auto& entry){
        return entry.first.owner==player||entry.first.agent==player;
    });
}
void Service::forget_planet(uint64_t planet){
    std::erase_if(delegations_,[&](const auto& entry){return entry.first.planet==planet;});
}

bool Service::valid_for(uint64_t now_ms,const std::function<bool(uint64_t)>& character,
                        const std::function<bool(uint64_t)>& player,const std::function<bool(uint64_t)>& planet)const{
    for(const auto& [id,state]:checkpoints_)
        if(!character(id)||state.report.interval.end_ms>now_ms)return false;
    for(const auto& [scope,term]:delegations_)
        if(!player(scope.owner)||!player(scope.agent)||!planet(scope.planet)||term.begin_ms>now_ms)return false;
    return true;
}

YAML::Node Service::save()const{
    YAML::Node out,checkpoints(YAML::NodeType::Sequence),delegations(YAML::NodeType::Sequence);
    for(const auto& [id,state]:checkpoints_){
        YAML::Node row;
        const auto& report=state.report;
        row["character"]=id;
        row["begin_ms"]=report.interval.begin_ms;
        row["end_ms"]=report.interval.end_ms;
        row["generation"]=report.interval.generation;
        row["offline"]=state.offline;
        row["pending_jobs"]=report.pending_jobs;
        row["work_ms"]=report.work_ms;
        row["energy"]=report.energy;
        row["freight"]=report.freight;
        checkpoints.push_back(row);
    }
    for(const auto& [scope,term]:delegations_){
        YAML::Node row;
        row["owner"]=scope.owner;
        row["planet"]=scope.planet;
        row["agent"]=scope.agent;
        row["action"]=uint32_t(scope.action);
        row["begin_ms"]=term.begin_ms;
        row["expires_ms"]=term.expires_ms;
        delegations.push_back(row);
    }
    out["checkpoints"]=checkpoints;
    out["delegations"]=delegations;
    return out;
}

bool Service::restore(const YAML::Node& snapshot){
    Service candidate;
    try{
        if(!snapshot.IsMap()||snapshot.size()!=2||!snapshot["checkpoints"].IsSequence()||
           !snapshot["delegations"].IsSequence())return false;
        for(const auto& row:snapshot["checkpoints"]){
            if(!row.IsMap()||row.size()!=9||!row["pending_jobs"].IsSequence())return false;
            const auto value=[&](const char* key){return row[key].as<uint64_t>();};
            const Interval interval{value("character"),value("begin_ms"),value("end_ms"),value("generation")};
            if(!interval.generation||!candidate.disconnect(interval.character,interval.begin_ms))return false;
            auto& state=candidate.checkpoints_.at(interval.character);
            state.report.interval.generation=interval.generation;
            const auto work=value("work_ms"),energy=value("energy"),freight=value("freight");
            if(row["offline"].as<bool>()){
                if(interval.begin_ms!=interval.end_ms||row["pending_jobs"].size()||work||energy||freight)return false;
            }else if(!candidate.handoff(interval,row["pending_jobs"].as<std::vector<uint64_t>>(),
                                         work,energy,freight))return false;
        }
        for(const auto& row:snapshot["delegations"]){
            if(!row.IsMap()||row.size()!=6)return false;
            const auto value=[&](const char* key){return row[key].as<uint64_t>();};
            const auto expires=value("expires_ms");
            if(!expires||!candidate.delegate(value("owner"),value("planet"),value("agent"),
                Action(row["action"].as<uint32_t>()),value("begin_ms"),expires))return false;
        }
        if(candidate.checkpoints_.size()!=snapshot["checkpoints"].size()||
           candidate.delegations_.size()!=snapshot["delegations"].size())return false;
    }catch(const YAML::Exception&){return false;}
    *this=std::move(candidate);
    return true;
}

} // namespace nautilus::business::civilization::offline
