#pragma once

#include "rule.hpp"
#include <algorithm>

namespace gamekit::combat {
namespace detail {
inline bool valid_defense(const DefenseInput& input) noexcept {
    return nonnegative(input.defense) && probability(input.resistance) && probability(input.block_rate) &&
           probability(input.block_damage_multiplier) && roll(input.block_roll);
}

inline DefenseResult mitigate(const Rule& rule, float raw, const DefenseInput& input) noexcept {
    double damage = raw;
    bool blocked = false;
    for (auto stage : rule.mitigation) {
        if (!stage) break;
        switch (stage) {
        case COMBAT_ARMOR:
            damage = rule.defense_rule == COMBAT_ATTACK_MINUS_DEFENSE
                ? std::max(0.0, damage - input.defense)
                : damage * rule.armor_scale / (double(rule.armor_scale) + input.defense);
            break;
        case COMBAT_RESISTANCE:
            damage *= 1.0 - input.resistance;
            break;
        case COMBAT_BLOCK:
            blocked = damage > 0 && input.block_roll < input.block_rate;
            if (blocked) damage *= input.block_damage_multiplier;
            break;
        }
    }
    const auto final_damage = static_cast<float>(std::clamp(damage, 0.0, double(raw)));
    return {final_damage, raw - final_damage, blocked ? 1u : 0u};
}
}

[[nodiscard]] inline Error calculate_defense(const Rule& rule, float raw, const DefenseInput& input,
                                             DefenseResult& out) noexcept {
    if (!valid_rule(rule) || !detail::nonnegative(raw) || !detail::valid_defense(input))
        return COMBAT_INVALID_ARGUMENT;
    out = detail::mitigate(rule, raw, input);
    return COMBAT_OK;
}
}
