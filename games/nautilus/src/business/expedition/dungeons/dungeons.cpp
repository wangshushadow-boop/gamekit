#include "nautilus/business/expedition/dungeons.hpp"
#include "gamekit/spawn/spawn.hpp"
#include <algorithm>
#include <random>
#include <yaml-cpp/yaml.h>

namespace nautilus::business::expedition::dungeons {
namespace {
constexpr uint32_t stages=2;
constexpr uint64_t seal=3;

bool valid(const Party& party){
    const auto& members=party.members;
    return !members.empty()&&members.front()&&
        std::ranges::adjacent_find(members,std::greater_equal<>{})==members.end()&&
        std::ranges::binary_search(members,party.id);
}

// 实例、队伍和代次共同决定机关位置，重连和恢复不重抽。
uint64_t mechanism(gamekit::instance::RunId run,uint64_t party){
    static const gamekit::spawn::SpawnPool gates(1,{{1,1},{2,1}},{{1,0}});
    std::seed_seq seed{run.instance,run.instance>>32,party,party>>32,run.generation,run.generation>>32};
    std::mt19937 rng(seed);
    return gates.choose(rng()*0x1.0p-32).value();
}
}

Vec3 ChallengeView::target_position()const{
    if(!target)return {};
    if(target==seal)return {0,0,-5};
    return {target==1?-3.:3.,0,0};
}

bool Service::accept(InstanceAddress dungeon,const Party& party){
    const auto [universe,instance]=dungeon;
    if(!universe||!instance||!valid(party))return false;
    const Key key{instance,party.id};
    if(runs_.contains(key))return false;
    gamekit::instance::Challenge challenge(instance,stages);
    if(!challenge.admit(challenge.run(),party.id,true))return false;
    Run run{universe,challenge,party.members,mechanism(challenge.run(),party.id),{}};
    return runs_.emplace(key,std::move(run)).second;
}

std::optional<ChallengeView> Service::assignment(InstanceAddress dungeon,const Party& party,uint64_t player)const{
    const auto it=runs_.find({dungeon.instance_id,party.id});
    if(it==runs_.end()||it->second.universe!=dungeon.universe_id||!valid(party)||
       !std::ranges::binary_search(party.members,player)||!std::ranges::binary_search(it->second.members,player))return {};
    const auto& run=it->second;
    const auto& challenge=run.challenge;
    return ChallengeView{party.id,dungeon.instance_id,challenge.run().generation,challenge.cleared(),challenge.completed(),
        challenge.completed()?0:challenge.cleared()?seal:run.mechanism,run.claimed.contains(player),
        run.members==party.members,!challenge.completed()||run.claimed.size()==run.members.size()};
}

std::optional<ChallengeView> Service::view(const InstanceBinding& binding,const Party& party)const{
    if(!binding.session||!binding.character_id||!binding.generation)return {};
    return assignment(binding.address,party,binding.player_id);
}

bool Service::interact(const InstanceBinding& binding,const Party& party,uint64_t generation,
                       uint64_t target,Vec3 position){
    const auto state=view(binding,party);
    if(!state||!target||target!=state->target||!state->roster_matches)return false;
    // 每个目标在同一代只出现一次。只有到达一米范围内的队员可以触发。
    const auto delta=sub(position,state->target_position());
    if(!(dot(delta,delta)<=ChallengeView::reach_m*ChallengeView::reach_m))return false;
    auto& run=runs_.at({state->instance,party.id});
    return run.challenge.advance({state->instance,generation},party.id,state->cleared+1)!=
           gamekit::instance::AdvanceResult::rejected;
}

bool Service::claim(const InstanceBinding& binding,const Party& party,uint64_t generation,
                    const std::function<bool()>& deliver){
    const auto state=view(binding,party);
    if(!deliver||!state||state->generation!=generation||!state->completed||state->claimed)return false;
    auto& claimed=runs_.at({state->instance,party.id}).claimed;
    claimed.insert(binding.player_id);
    if(deliver())return true;
    claimed.erase(binding.player_id);
    return false;
}

bool Service::reset(const InstanceBinding& binding,const Party& party,uint64_t generation){
    // 没有交付的奖励保留在原代次，队长不能用重置冲掉队友的待领物品。
    const auto state=view(binding,party);
    if(binding.player_id!=party.id||!state||!state->can_reset)return false;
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
        row["layout_version"]=2;
        row["cleared"]=run.challenge.cleared();
        row["claimed"]=std::vector<uint64_t>(run.claimed.begin(),run.claimed.end());
        rows.push_back(row);
    }
    return rows;
}

bool Service::restore(const YAML::Node& rows){
    if(!rows.IsSequence())return false;
    Service candidate;
    try{
        for(const auto& row:rows){
            if(!row.IsMap()||row.size()!=8||row["layout_version"].as<uint32_t>()!=2||!row["claimed"].IsSequence())return false;
            const auto universe=row["universe"].as<uint64_t>(),instance=row["instance"].as<uint64_t>();
            const auto generation=row["generation"].as<uint64_t>();
            Party party{row["party"].as<uint64_t>(),row["members"].as<std::vector<uint64_t>>()};
            const auto cleared=row["cleared"].as<uint32_t>();
            if(!universe||!instance||!valid(party))return false;
            gamekit::instance::Challenge challenge(instance,stages);
            if(!challenge.restore({{instance,generation},stages,party.id,cleared}))return false;
            Run run{universe,challenge,std::move(party.members),mechanism(challenge.run(),party.id),{}};
            for(const auto& value:row["claimed"]){
                const auto player=value.as<uint64_t>();
                if(!challenge.completed()||!std::ranges::binary_search(run.members,player)||
                   !run.claimed.insert(player).second)return false;
            }
            if(!candidate.runs_.emplace(Key{instance,party.id},std::move(run)).second)return false;
        }
    }catch(const YAML::Exception&){return false;}
    *this=std::move(candidate);
    return true;
}

} // namespace nautilus::business::expedition::dungeons
