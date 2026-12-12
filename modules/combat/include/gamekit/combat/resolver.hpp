#pragma once

#include "damage.hpp"
#include "defense.hpp"
#include "hit.hpp"
#include <span>

namespace gamekit::combat {
namespace detail {
// 入口已校验共享规则。无论是否命中，每一行都独立校验完整输入。
inline AttackResult resolve_row(const Rule& rule, const AttackInput& input) noexcept {
    AttackResult result{};
    if (!valid_hit(input.hit) || !valid_damage(input.damage) || !valid_defense(input.defense)) {
        result.error = COMBAT_INVALID_ARGUMENT;
        return result;
    }
    if (!hit(rule, input.hit)) return result;

    DamageResult raw{};
    result.error = damage(rule, input.damage, raw);
    if (result.error != COMBAT_OK) return result;
    const auto defense = mitigate(rule, raw.raw_damage, input.defense);
    result.hit = 1;
    result.critical = raw.critical;
    result.blocked = defense.blocked;
    result.raw_damage = raw.raw_damage;
    result.damage_reduction = defense.damage_reduction;
    result.final_damage = defense.final_damage;
    return result;
}
}

[[nodiscard]] inline Error resolve_attack(const Rule& rule, const AttackInput& input, AttackResult& out) noexcept {
    if (!valid_rule(rule)) {
        out = {};
        out.error = COMBAT_INVALID_ARGUMENT;
    } else {
        out = detail::resolve_row(rule, input);
    }
    return out.error;
}

[[nodiscard]] inline Error resolve_attacks(const Rule& rule, std::span<const AttackInput> inputs,
                                           std::span<AttackResult> out) noexcept {
    if (!valid_rule(rule) || inputs.size() != out.size()) return COMBAT_INVALID_ARGUMENT;
    for (std::size_t i = 0; i < inputs.size(); ++i) out[i] = detail::resolve_row(rule, inputs[i]);
    return COMBAT_OK;
}
}
