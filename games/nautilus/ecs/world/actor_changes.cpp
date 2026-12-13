#include "nautilus/ecs/world/actor_changes.hpp"
#include <stdexcept>

namespace nautilus {
ActorChanges::Change& ActorChanges::change(ActorId id){
    if(pending_.empty())revision_=world_.revision();
    return pending_[id];
}

void ActorChanges::create(ActorRuntime&& actor,ActorRequirements required){
    auto& next=change(actor.id);
    if(!actor.id||world_.find(actor.id)||next.created||!ActorWorld::satisfies(actor,required)){
        conflict_=true;
        return;
    }
    next.created=std::make_unique<ActorRuntime>(std::move(actor));
}

void ActorChanges::retire(ActorId id){
    auto& next=change(id);
    if(next.retired)conflict_=true;
    next.retired=true;
}

void ActorChanges::add_input(ActorId id){
    auto& input=change(id).input;
    if(input)conflict_=true;
    else input.emplace(std::make_unique<ActorInputState>());
}
void ActorChanges::remove_input(ActorId id){
    auto& input=change(id).input;
    if(input)conflict_=true;
    else input.emplace();
}
void ActorChanges::add_ability(ActorId id){
    auto& ability=change(id).ability;
    if(ability)conflict_=true;
    else ability.emplace(std::make_unique<AbilityRuntime>());
}
void ActorChanges::remove_ability(ActorId id){
    auto& ability=change(id).ability;
    if(ability)conflict_=true;
    else ability.emplace();
}

bool ActorChanges::valid() const{
    if(conflict_||revision_!=world_.revision())return false;
    std::set<uint64_t> players,sessions;
    for(const auto& [id,next]:pending_){
        const auto* actor=world_.find(id);
        if(next.created){
            if(actor||next.retired||next.input||next.ability)return false;
            const auto& binding=next.created->controller();
            if(!binding.valid())return false;
            if(next.created->player_controlled()&&
                (!players.insert(binding.player_id).second||!sessions.insert(binding.session).second))return false;
        }else{
            if(!actor||(next.retired&&(next.input||next.ability)))return false;
            if(next.input&&bool(*next.input)==bool(actor->control))return false;
            if(next.ability&&bool(*next.ability)==bool(actor->combat))return false;
        }
    }
    // 同批退场也不能隐式交接控制权。普通 NPC 创建只检查新行，不扫描旧表。
    if(!players.empty())for(const auto& actor:world_){
        const auto& binding=actor.controller();
        if(players.contains(binding.player_id)||sessions.contains(binding.session))return false;
    }
    return true;
}

bool ActorChanges::flush(){
    if(world_.structure_locked())return false;
    if(pending_.empty())return true;
    const bool accepted=valid();
    conflict_=false;
    auto batch=std::exchange(pending_,{});
    if(!accepted)return false;

    // 预检后只有本实例写入者能改表。增删移动行后，按编号重新查找组件。
    for(auto& [id,next]:batch){
        if(next.created){
            if(!world_.append(std::move(*next.created)))throw std::logic_error("actor append after validation");
        }else if(next.retired){
            if(!world_.erase(id))throw std::logic_error("actor erase after validation");
        }else{
            auto& actor=*world_.find(id);
            if(next.input)actor.control.value_=std::move(*next.input);
            if(next.ability)actor.combat.value_=std::move(*next.ability);
            ++world_.structure_.revision;
        }
    }
    return true;
}
}
