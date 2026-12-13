#include "nautilus/ecs/systems/combat_system.hpp"
#include "nautilus/ecs/systems/action_system.hpp"
#include <algorithm>
#include <stdexcept>
#include <utility>

namespace nautilus {
namespace {
void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
template<class T> auto value(T result){require(bool(result),"Game Kit operation failed");return std::move(result.value);}
}
// 有界事件队列不进入存档；事件序号由战斗系统统一分配。
void CombatSystem::record_impact(nautilus_impact impact){
    if(impacts_.size()>=256)impacts_.pop_front();
    impact.event_id=next_impact_id_++;
    impacts_.push_back(impact);
}
uint32_t CombatSystem::read_impacts(std::span<nautilus_impact> out){
    uint32_t written=0;
    while(written<out.size()&&!impacts_.empty()){out[written++]=impacts_.front();impacts_.pop_front();}
    return written;
}
bool CombatSystem::permits_contact(const ActorRuntime& target,const ActionSystem& actions)const noexcept{
    return !(actions.actor_tags(target)&action_tags::invulnerable);
}
std::optional<HitSettlement> CombatSystem::settle(gamekit::character::CharacterManager& characters,ActionSystem& actions,
    const Config& config,ActorRuntime& a,ActorRuntime& b,const HitFacts& facts,const HitReactionFacts& reaction){
    const auto source=a.id,target=b.id;
    if(!a.present()||!b.present()||b.behavior.mode==NAUTILUS_REST)return {};
    const auto from=characters.get_snapshot(source),to=characters.get_snapshot(target);
    if(!from||!to)return {};
    const auto& body=a.action.state.body();
    const auto resolved=combat_.resolve_action(
        {source,body.serial(),actions.execution(a),from.value.alive,a.player_controlled()||a.ai_controlled(),
         a.combat&&a.combat->effect_started_,body.elapsed(),
         a.combat?a.combat->attack_windup_+a.combat->attack_active_:0.},
        facts,{target,to.value.alive,to.value.effective_attributes.at("defense")},
        {source,target,permits_contact(b,actions)&&actions.can_attack(source,target)});
    if(!resolved)return {};
    const bool launched=facts.kind==AbilityKind::projectile,innate=facts.kind==AbilityKind::contact_charge;
    HitSettlement out;
    out.attack=resolved->attack;
    // Character 统一处理资源上下限和死亡，实际伤害取提交前后的生命差。
    out.health = value(characters.apply_resource_delta(target, "health", -out.attack.final_damage));
    out.damage=std::max(0.f,to.value.resources.at("health")-out.health.current);
    if(a.combat&&!launched&&!innate)++a.combat->attack_debug_.applied_hits;
    const auto& result=out.attack;const auto& change=out.health;
    const auto target_tags=actions.actor_tags(b);
    out.impact_flags=(result.blocked?NAUTILUS_IMPACT_BLOCKED:0u)|
        (result.critical?NAUTILUS_IMPACT_CRITICAL:0u)|(change.died?NAUTILUS_IMPACT_KILLED:0u)|
        (reaction.heavy?NAUTILUS_IMPACT_HEAVY:0u)|(reaction.counter?NAUTILUS_IMPACT_COUNTER:0u)|
        (result.blocked&&facts.perfect?NAUTILUS_IMPACT_PERFECT_GUARD:0u);
    // 防御、韧性、硬直和强制位移都是权威规则，而非地表接触检测的职责。
    if(b.combat&&result.blocked&&!change.died){
        actions.consume_guard(b,facts.perfect,reaction.impact_scale);
        if(facts.perfect){
            if(innate)actions.interrupt_innate(a,config.perfect_guard_stun_s);
            else if(!launched){actions.cancel_attack(a);timed::apply(a.reaction.effects,timed::hit_stun,config.perfect_guard_stun_s);}
        }
    }
    if(out.damage>0&&!result.blocked&&!change.died){
        const auto impact=reaction.impact_scale;
        b.reaction.poise_damage+=impact;
        const double poise=b.profile.poise*
            ((target_tags&action_tags::poise_boosted)?config.charge_poise_scale:1.);
        if(!(target_tags&action_tags::super_armor)&&!b.reaction.effects.contains(timed::hit_stun_cooldown)&&b.reaction.poise_damage+1e-9>=poise){
            b.reaction.poise_damage=0;
            const double duration=config.hit_stun_s*impact;
            timed::apply(b.reaction.effects,timed::hit_stun,duration);
            timed::apply(b.reaction.effects,timed::hit_stun_cooldown,std::max(config.hit_stun_cooldown_s,duration));
            b.reaction.push.push_remaining_m=config.knockback_m*impact;
            b.reaction.push.push_remaining_s=config.knockback_s*impact;b.reaction.push.push_direction=reaction.push_direction;
            out.impact_flags|=NAUTILUS_IMPACT_STAGGER;
            if(actions.execution(b).kind!=AbilityKind::contact_charge)actions.clear_actor_actions(b);
        }
    }
    const auto& order=b.spawn.order;
    const bool boss=order&&order->duty==business::civilization::npc::Duty::boss;
    if(out.damage>0&&a.player_controlled()&&(boss||(b.player_controlled()&&change.died)))
        hits_.push_back({a.controller().player_id,b.controller().player_id,boss?order->id:0,
                         boss?order->round:0,out.damage,change.died});
    if(change.died&&b.player_controlled()&&a.spawn.order&&
       a.spawn.order->duty==business::civilization::npc::Duty::reinforcement)
        hits_.push_back({0,b.controller().player_id,0,0,out.damage,true,a.spawn.order->id});
    if(change.died){actions.clear_actor_actions(b);b.reaction.clear_reactions();}
    return out;
}
}
