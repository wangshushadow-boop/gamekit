#pragma once
#include "combat_types.hpp"
#include <span>
namespace gamekit::combat {
bool valid_rule(const Rule& rule) noexcept;
Error calculate_hit(const Rule& rule,const HitInput& input,std::uint32_t& out) noexcept;
Error calculate_damage(const Rule& rule,const DamageInput& input,DamageResult& out) noexcept;
Error calculate_defense(const Rule& rule,float raw_damage,const DefenseInput& input,DefenseResult& out) noexcept;
Error calculate_effect(const EffectInput& input,EffectResult& out) noexcept;
Error resolve_attack(const Rule& rule,const AttackInput& input,AttackResult& out) noexcept;
Error resolve_attacks(const Rule& rule,std::span<const AttackInput> inputs,std::span<AttackResult> out) noexcept;
Error query_targets(const TargetQuery& query,std::span<const TargetCandidate> candidates,std::span<std::uint32_t> out) noexcept;
}
