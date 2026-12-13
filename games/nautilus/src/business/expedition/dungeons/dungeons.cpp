#include "nautilus/business/expedition/dungeons.hpp"
#include "gamekit/spawn/spawn.hpp"
#include <algorithm>
#include <random>
#include <yaml-cpp/yaml.h>

namespace nautilus::business::expedition::dungeons {
namespace {
constexpr uint32_t stages=2;
constexpr uint64_t boss=3;

bool valid(const Party& party){
    const auto& members=party.members;
    return !members.empty()&&members.front()&&
        std::ranges::adjacent_find(members,std::greater_equal<>{})==members.end()&&
        std::ranges::binary_search(members,party.id);
}

bool eligible_member(const InstanceBinding& binding,const Party& party){
    return binding.address.universe_id&&binding.address.instance_id&&binding.session&&binding.character_id&&
        binding.generation&&valid(party)&&std::ranges::binary_search(party.members,binding.player_id);
}

// 布局版本 1。实例、队伍和代次共同决定机关位置，重连和恢复不重抽。
uint64_t mechanism(gamekit::instance::RunId run,uint64_t party){
    static const gamekit::spawn::SpawnPool gates(1,{{1,1},{2,1}},{{1,0}});
    std::seed_seq seed{run.instance,run.instance>>32,party,party>>32,run.generation,run.generation>>32};
    std::mt19937 rng(seed);
    return gates.choose(rng()*0x1.0p-32).value();
}
}

ChallengeView Service::Run::view()const{
    const auto id=challenge.run();
    return {challenge.party(),id.instance,id.generation,challenge.cleared(),challenge.completed(),
            challenge.completed()?0:challenge.cleared()?boss:mechanism};
}

std::optional<ChallengeView> Service::enter(const InstanceBinding& binding,const Party& party,bool eligible){
    if(!eligible||!eligible_member(binding,party))return {};
    const auto [universe,instance]=binding.address;
    const Key key{instance,party.id};
    if(runs_.contains(key))return view(binding,party);
    gamekit::instance::Challenge challenge(instance,stages);
    if(!challenge.admit(challenge.run(),party.id,eligible))return {};
    Run run{universe,challenge,party.members,mechanism(challenge.run(),party.id),{}};
    return runs_.emplace(key,std::move(run)).first->second.view();
}

std::optional<ChallengeView> Service::view(const InstanceBinding& binding,const Party& party)const{
    const auto it=runs_.find({binding.address.instance_id,party.id});
    if(it==runs_.end()||it->second.universe!=binding.address.universe_id||!eligible_member(binding,party)||
       !std::ranges::binary_search(it->second.members,binding.player_id))return {};
    return it->second.view();
}

bool Service::advance_challenge(const InstanceBinding& binding,const Party& party,uint64_t generation,
                                uint64_t target,uint64_t fact_id){
    const auto state=view(binding,party);
    if(!state||!fact_id||!target||target!=state->target)return false;
    auto& run=runs_.at({state->instance,party.id});
    if(std::ranges::find(run.facts,fact_id)!=run.facts.end())return false;
    if(run.challenge.advance({state->instance,generation},party.id,state->cleared+1)==
       gamekit::instance::AdvanceResult::rejected)return false;
    run.facts.push_back(fact_id);
    return true;
}

bool Service::reset(const InstanceBinding& binding,const Party& party,uint64_t generation){
    if(binding.player_id!=party.id||!view(binding,party))return false;
    auto& run=runs_.at({binding.address.instance_id,party.id});
    auto next=run.challenge;
    if(!next.reset({binding.address.instance_id,generation})||!next.admit(next.run(),party.id,true))return false;
    run={run.universe,next,party.members,mechanism(next.run(),party.id),{}};
    return true;
}

bool Service::references(uint64_t player)const{
    return std::ranges::any_of(runs_,[&](const auto& entry){
        return std::ranges::binary_search(entry.second.members,player);
    });
}

bool Service::references_instance(uint64_t instance)const{
    const auto it=runs_.lower_bound({instance,0});
    return it!=runs_.end()&&it->first.first==instance;
}

bool Service::valid_for(const std::function<bool(uint64_t)>& valid_player,
                        const std::function<bool(InstanceAddress)>& valid_dungeon)const{
    for(const auto& [key,run]:runs_)
        if(!valid_dungeon({run.universe,key.first})||!std::ranges::all_of(run.members,valid_player))return false;
    return true;
}

YAML::Node Service::save()const{
    YAML::Node rows(YAML::NodeType::Sequence);
    for(const auto& [key,run]:runs_){
        YAML::Node row;
        row["universe"]=run.universe;
        row["instance"]=key.first;
        row["party"]=key.second;
        row["generation"]=run.challenge.run().generation;
        row["members"]=run.members;
        row["layout_version"]=1;
        row["facts"]=run.facts;
        rows.push_back(row);
    }
    return rows;
}

bool Service::restore(const YAML::Node& rows){
    if(!rows.IsSequence())return false;
    Service candidate;
    try{
        for(const auto& row:rows){
            if(!row.IsMap()||row.size()!=7||row["layout_version"].as<uint32_t>()!=1)return false;
            const auto universe=row["universe"].as<uint64_t>(),instance=row["instance"].as<uint64_t>();
            const auto generation=row["generation"].as<uint64_t>();
            Party party{row["party"].as<uint64_t>(),row["members"].as<std::vector<uint64_t>>()};
            auto facts=row["facts"].as<std::vector<uint64_t>>();
            if(!universe||!instance||!valid(party)||facts.size()>stages||
               std::ranges::find(facts,0)!=facts.end()||std::ranges::adjacent_find(facts)!=facts.end())return false;
            // 每关恰有一条事实，按顺序重建进度，不另存完成标记。
            gamekit::instance::Challenge challenge(instance,stages);
            if(!challenge.restore({{instance,generation},stages,party.id,static_cast<uint32_t>(facts.size())}))return false;
            Run run{universe,challenge,std::move(party.members),mechanism(challenge.run(),party.id),std::move(facts)};
            if(!candidate.runs_.emplace(Key{instance,party.id},std::move(run)).second)return false;
        }
    }catch(const YAML::Exception&){return false;}
    *this=std::move(candidate);
    return true;
}

} // namespace nautilus::business::expedition::dungeons
