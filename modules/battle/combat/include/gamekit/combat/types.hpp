#pragma once

#include "combat_api.h"
#include <cstdint>

namespace gamekit::combat {
// C++ 与 C 共用数值布局，单次和批量接口直接使用相同的输入输出。
using Error = combat_error;
using Rule = combat_rule;
using HitInput = combat_hit_input;
using DamageInput = combat_damage_input;
using DefenseInput = combat_defense_input;
using DamageResult = combat_damage_result;
using DefenseResult = combat_defense_result;
using AttackInput = combat_attack_input;
using AttackResult = combat_attack_result;
}
