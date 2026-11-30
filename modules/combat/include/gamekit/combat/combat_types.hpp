#pragma once
#include "combat_api.h"
#include <cstdint>
#include <string>
namespace gamekit::combat {
// 原生 C++ 和 C ABI 共用固定宽度数据布局，不维护两份数值结构。
using Rule = combat_rule;
using HitInput = combat_hit_input;
using DamageInput = combat_damage_input;
using DefenseInput = combat_defense_input;
using DamageResult = combat_damage_result;
using DefenseResult = combat_defense_result;
using AttackInput = combat_attack_input;
using AttackResult = combat_attack_result;
using EffectInput = combat_effect_input;
using EffectResult = combat_effect_result;
using TargetQuery = combat_target_query;
using TargetCandidate = combat_target_candidate;
using Error = combat_error;
struct CombatDefinition {
    std::uint32_t schema_version = 1;
    std::string id;
    Rule rule{};
};
template<class T> struct Result {
    Error error=COMBAT_OK;
    T value{};
    explicit operator bool() const noexcept {return error==COMBAT_OK;}
};
}
