#include "nautilus/business/simulation/combat.hpp"
#include "nautilus/core/timing.hpp"
#include "nautilus/rules/config_document.hpp"
#include "gamekit/combat/resolver.hpp"
#include "gamekit/combat/template_loader.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace nautilus::business::simulation::combat {
namespace co=gamekit::combat;
namespace {
bool current_contact(const ActorFacts& actor,const HitFacts& hit,ActorId target){
    if(!actor.controlled||hit.projectile_id||!hit.action_serial||hit.action_serial!=actor.serial||
       actor.execution.kind!=hit.kind)return false;
    if(hit.kind==AbilityKind::contact_charge)
        return actor.execution.phase==AbilityPhase::active&&actor.execution.target==target;
    // 固定步可能跨过有效段终点，最后一段扫掠仍需结算。
    return hit.kind==AbilityKind::melee&&actor.effect_started&&
        (actor.execution.phase==AbilityPhase::active||actor.execution.phase==AbilityPhase::recovery)&&
        actor.elapsed_s-motion_step_s<actor.active_end_s-1e-9;
}
}

void Service::load_rules(const std::filesystem::path& root){
    const auto melee=co::parse_template(load_section(root,"battle.combat.melee"));
    const auto projectile=co::parse_template(load_section(root,"battle.combat.projectile"));
    if(!melee||!projectile||!(melee.value.rule.stages&COMBAT_CHECK_HIT)||
       !(projectile.value.rule.stages&COMBAT_CHECK_HIT))
        throw std::runtime_error("Nautilus combat requires valid rules with a hit stage");
    rule_=melee.value.rule;
    projectile_rule_=projectile.value.rule;
}

float Service::roll(){
    return std::min(std::generate_canonical<float,24>(rng_),std::nextafter(1.f,0.f));
}

bool ActionCommit::contains(ActorId target)const noexcept{
    return std::find(targets_.begin(),targets_.end(),target)!=targets_.end();
}
void ActionCommit::claim_target(ActorId target){
    if(target&&!contains(target))targets_.push_back(target);
}
ActionCommit& Service::action_commit(ActorId actor,uint64_t serial){
    auto& entry=commits_[actor];
    if(entry.serial_!=serial){entry={};entry.serial_=serial;}
    return entry;
}
bool Service::launch(ActorId actor,uint64_t projectile){
    return actor&&projectile&&flights_.emplace(projectile,actor).second;
}
void Service::retire_actor(ActorId actor)noexcept{
    commits_.erase(actor);
    std::erase_if(flights_,[actor](const auto& entry){return entry.second==actor;});
}

std::optional<ActionView> Service::resolve_action(const ActorFacts& actor,const HitFacts& hit,
                                                 TargetFacts target,Permission permission){
    if(!actor.id||!actor.alive||!target.id||!target.alive||actor.id==target.id||
       !permission.allowed||permission.actor!=actor.id||permission.target!=target.id)return {};

    const bool launched=hit.kind==AbilityKind::projectile;
    ActionCommit* ledger=nullptr;
    if(launched){
        // 发射后不再依赖当前动作或控制权，每个飞行实体只能命中一次。
        const auto flight=flights_.find(hit.projectile_id);
        if(hit.action_serial||flight==flights_.end()||flight->second!=actor.id)return {};
    }else{
        // 先复核动作，迟到的接触不得清空当前动作的去重记录。
        if(!current_contact(actor,hit,target.id))return {};
        ledger=&action_commit(actor.id,actor.serial);
        if(ledger->contains(target.id))return {};
    }
    auto rule=launched?projectile_rule_:rule_;
    if(hit.range_override)rule.range_m=*hit.range_override;
    rule.damage_multiplier*=hit.damage_scale;
    const co::AttackInput input{
        {hit.external_contact?COMBAT_HIT_EXTERNAL:COMBAT_HIT_GEOMETRY,hit.external_contact?1u:0u,
         hit.distance_m,hit.angle_deg,roll()},
        {hit.attack,roll()},{target.defense,0,hit.blocked?1.f:0.f,hit.perfect?0.f:hit.guard_factor,0}};
    ActionView out{launched?AbilityPhase::active:actor.execution.phase,target.id,{}};
    if(co::resolve_attack(rule,input,out.attack)!=COMBAT_OK||!out.attack.hit)return {};
    if(ledger)ledger->claim_target(target.id);
    else retire_projectile(hit.projectile_id);
    return out;
}

} // namespace nautilus::business::simulation::combat
