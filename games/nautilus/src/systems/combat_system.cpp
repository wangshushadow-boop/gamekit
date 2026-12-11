#include "nautilus/systems/combat_system.hpp"
#include "nautilus/systems/combat_relations.hpp"
#include "gamekit/combat/template_loader.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <utility>

namespace nautilus {
namespace {
[[maybe_unused]] void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
template<class T> auto value(T result){require(bool(result),"Game Kit operation failed");return std::move(result.value);}
}
namespace co=gamekit::combat;
void CombatSystem::load_rules(const std::filesystem::path& root){
    rule_=value(co::load_template(root/"combat.yaml")).rule;
    projectile_rule_=value(co::load_template(root/"templates/combat/projectile.yaml")).rule;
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
std::optional<HitSettlement> CombatSystem::settle(gamekit::character::CharacterManager& characters,uint64_t source,uint64_t target,const HitFacts& facts){
    if(!source||!target||source==target)return {};
    const auto from=characters.get_snapshot(source),to=characters.get_snapshot(target);
    if(!from||!to||!from.value.alive||!to.value.alive||!hostile(from.value.faction,to.value.faction))return {};
    auto rule=facts.projectile?projectile_rule_:rule_;
    if(facts.range_override)rule.range_m=*facts.range_override;
    rule.damage_multiplier*=facts.damage_scale;
    co::AttackInput input{{facts.external_contact?COMBAT_HIT_EXTERNAL:COMBAT_HIT_GEOMETRY,facts.external_contact?1u:0u,
        facts.distance_m,facts.angle_deg,roll()},
        {facts.attack,roll()},{to.value.effective_attributes.defense,0,facts.blocked?1.f:0.f,facts.perfect?0.f:facts.guard_factor,0}};
    HitSettlement out;
    require(co::resolve_attack(rule,input,out.attack)==COMBAT_OK,"combat resolve");
    if(!out.attack.hit)return {};
    co::EffectResult effect{};
    require(co::calculate_effect({to.value.health,to.value.effective_attributes.max_health,-out.attack.final_damage},effect)==COMBAT_OK,"combat effect");
    out.health=value(characters.apply_health_delta(target,effect.applied_delta));
    out.damage=std::max(0.f,to.value.health-out.health.health);
    return out;
}
}
