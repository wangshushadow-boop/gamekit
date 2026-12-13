#include "nautilus/game_host.hpp"
#include "nautilus/world_services.hpp"
#include <algorithm>

namespace nautilus {
namespace war=business::community::warfare;

void WorldServices::prepare_battles(){
    // 只在场景写权限归还给宿主时发布下一步的交战关系，工作线程不访问宿主业务状态。
    const auto active=warfare_.ongoing();
    host_.scenes_.for_each_active([&](uint64_t id){
        if(host_.instance_busy(id)||host_.directory_.kind(id)!=SceneKind::surface)return;
        auto& scene=host_.surface_scene(id);
        std::set<std::pair<ActorId,ActorId>> pairs;
        for(const auto& battle:active){
            if(!battle.landed||battle.target.instance!=id)continue;
            if(battle.response_id&&(!access(battle.attacker,battle.target.planet,Action::damage,battle.principal).allowed||
                                    !access(battle.owner,battle.target.planet,Action::defend).allowed))continue;
            const bool changed=std::ranges::any_of(battle.participants,[&](const auto& participant){
                const auto now=membership(participant.player);
                return !now||now->guild!=participant.guild||now->party!=participant.party;
            });
            if(changed)continue;
            std::map<uint64_t,ActorId> actors;
            for(const auto& actor:scene.actors_)
                if(actor.player_controlled())actors.emplace(actor.controller().player_id,actor.id);
            for(const auto& from:battle.participants){
                if(!actors.contains(from.player))continue;
                for(const auto& to:battle.participants)
                    if(actors.contains(to.player)&&war::Service::opposed(battle,from.player,to.player))
                        pairs.emplace(actors.at(from.player),actors.at(to.player));
            }
            if(!battle.response_id||!actors.contains(battle.attacker)||!actors.contains(battle.owner))continue;
            const auto alarm=incident(battle.response_id);
            if(!alarm||alarm->status!=business::community::law_enforcement::Status::dispatched)continue;
            for(const auto& actor:scene.actors_){
                const auto& duty=actor.spawn.order;
                if(duty&&duty->duty==business::civilization::npc::Duty::reinforcement&&duty->id==battle.response_id)
                    pairs.emplace(actor.id,actors.at(battle.attacker));
            }
        }
        scene.action_system_.set_opponents(std::move(pairs));
    });
}

void WorldServices::settle_defeat(InstanceAddress at,uint64_t victor,uint64_t defeated,uint64_t response){
    const auto battle=warfare_.active_for(defeated);
    if(!battle||!battle->landed||battle->target.instance!=at.instance_id)return;
    // 治安员只代表本案守方，不能将其他分线或过期警情的击败计入据点。
    if(response){
        const auto alarm=incident(response);
        if(response!=battle->response_id||battle->attacker!=defeated||!alarm||
           alarm->status!=business::community::law_enforcement::Status::dispatched)return;
        victor=battle->owner;
    }
    if(!war::Service::opposed(*battle,victor,defeated))return;
    const auto a=host_.online_.find(victor),b=host_.online_.find(defeated);
    if(a==host_.online_.end()||b==host_.online_.end()||a->second.address!=at||b->second.address!=at)return;
    uint64_t fact=1;
    for(const auto& loss:battle->losses)fact=std::max(fact,loss.fact_id+1);
    for(const auto& damage:battle->rebuild)fact=std::max(fact,damage.fact_id+1);
    if(record_defeat(battle->target,fact,a->second,b->second))prepare_battles();
}
}
