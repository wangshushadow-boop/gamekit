#include "nautilus/ecs/systems/combat_system.hpp"
#include "nautilus/rules/config_document.hpp"
#include "nautilus/core/timing.hpp"
#include "nautilus/rules/combat_relations.hpp"
#include "nautilus/ecs/systems/action_system.hpp"
#include "gamekit/combat/resolver.hpp"
#include "gamekit/combat/template_loader.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace nautilus {
namespace {
void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
template<class T> auto value(T result){require(bool(result),"Game Kit operation failed");return std::move(result.value);}

bool current_contact(const ActionSystem& actions,const ActorRuntime& source,ActorId target,
                     const HitFacts& hit,const HitReactionFacts& reaction){
    // 投射物由飞行实体消费一次，发射后不再依赖当前动作或控制权。
    if(reaction.launched)return hit.projectile&&!reaction.innate&&!hit.action_serial;
    const auto& body=source.action.state.body();
    if(hit.projectile||!hit.action_serial||hit.action_serial!=body.serial()||
       (!source.player_controlled()&&!source.ai_controlled()))return false;
    const auto active=actions.execution(source);
    if(reaction.innate)return active.kind==AbilityKind::contact_charge&&
        active.phase==AbilityPhase::active&&active.target==target;
    if(active.kind!=AbilityKind::melee||!source.combat->effect_started_)return false;
    // 固定步可能跨过有效段终点，最后一段扫掠仍需结算。
    const auto end=source.combat->attack_windup_+source.combat->attack_active_;
    return body.elapsed()-motion_step_s<end-1e-9;
}
}
namespace co=gamekit::combat;
void CombatSystem::load_rules(const std::filesystem::path& root){
    const auto melee=value(co::parse_template(load_section(root,"battle.combat.melee"))).rule;
    const auto projectile=value(co::parse_template(load_section(root,"battle.combat.projectile"))).rule;
    // 两类攻击都要求接触验证，全部通过后再一起更新。
    for(const auto& rule:{melee,projectile})
        require(rule.stages&COMBAT_CHECK_HIT,"Nautilus combat requires hit stage");
    rule_=melee;
    projectile_rule_=projectile;
}
float CombatSystem::roll(){return std::min(std::generate_canonical<float,24>(rng_),std::nextafter(1.f,0.f));}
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
bool AuthorityActionCommit::contains(uint64_t id)const noexcept{
    return std::find(targets.begin(),targets.end(),id)!=targets.end();
}
bool AuthorityActionCommit::claim_target(uint64_t id){
    if(!id||contains(id))return false;
    targets.push_back(id);return true;
}
AuthorityActionCommit& CombatSystem::action_commit(uint64_t actor,uint64_t serial){
    auto& entry=commits_[actor];
    if(entry.serial!=serial){entry={};entry.serial=serial;}
    return entry;
}
bool CombatSystem::permits_contact(const ActorRuntime& target,const ActionSystem& actions)const noexcept{
    return !(actions.actor_tags(target)&action_tags::invulnerable);
}
std::optional<HitSettlement> CombatSystem::settle(gamekit::character::CharacterManager& characters,ActionSystem& actions,
    const Config& config,ActorRuntime& a,ActorRuntime& b,const HitFacts& facts,const HitReactionFacts& reaction){
    const auto source=a.id,target=b.id;
    if(!a.present()||!b.present()||source==target||b.behavior.mode==NAUTILUS_REST||
       !current_contact(actions,a,target,facts,reaction)||!permits_contact(b,actions))return {};
    const auto from=characters.get_snapshot(source),to=characters.get_snapshot(target);
    if(!from||!to||!from.value.alive||!to.value.alive||!hostile(from.value.faction,to.value.faction))return {};
    // 先核对动作序号，再访问账本。迟到的命中不能重置当前动作已命中的目标。
    auto* ledger=reaction.launched?nullptr:&action_commit(source,facts.action_serial);
    if(ledger&&ledger->contains(target))return {};
    auto rule=facts.projectile?projectile_rule_:rule_;
    if(facts.range_override)rule.range_m=*facts.range_override;
    rule.damage_multiplier*=facts.damage_scale;
    co::AttackInput input{{facts.external_contact?COMBAT_HIT_EXTERNAL:COMBAT_HIT_GEOMETRY,facts.external_contact?1u:0u,
        facts.distance_m,facts.angle_deg,roll()},
        {facts.attack,roll()},{to.value.effective_attributes.at("defense"),0,facts.blocked?1.f:0.f,facts.perfect?0.f:facts.guard_factor,0}};
    HitSettlement out;
    require(co::resolve_attack(rule,input,out.attack)==COMBAT_OK,"combat resolve");
    if(!out.attack.hit)return {};
    if(ledger)ledger->claim_target(target);
    // Character 统一处理资源上下限和死亡，实际伤害取提交前后的生命差。
    out.health = value(characters.apply_resource_delta(target, "health", -out.attack.final_damage));
    out.damage=std::max(0.f,to.value.resources.at("health")-out.health.current);
    if(a.combat&&!reaction.launched&&!reaction.innate)++a.combat->attack_debug_.applied_hits;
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
            if(reaction.innate)actions.interrupt_innate(a,config.perfect_guard_stun_s);
            else if(!reaction.launched){actions.cancel_attack(a);timed::apply(a.reaction.effects,timed::hit_stun,config.perfect_guard_stun_s);}
        }
    }
    if(out.damage>0&&!result.blocked&&!change.died){
        const auto impact=reaction.impact_scale;
        b.reaction.poise_damage+=impact;
        const double poise=(b.kind==NAUTILUS_PLAYER?config.human_poise:b.kind==NAUTILUS_RABBIT?config.rabbit_poise:config.beast_poise)*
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
    if(change.died){actions.clear_actor_actions(b);b.reaction.clear_reactions();}
    return out;
}
}
