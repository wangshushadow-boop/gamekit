#pragma once

#include "rule.hpp"
#include <limits>

namespace gamekit::combat {
namespace detail {
inline bool valid_damage(const DamageInput& input) noexcept {
    return nonnegative(input.attack) && roll(input.critical_roll);
}

inline Error damage(const Rule& rule, const DamageInput& input, DamageResult& out) noexcept {
    const bool critical = (rule.stages & COMBAT_CRITICAL) && input.critical_roll < rule.critical_rate;
    const double scale = (rule.stages & COMBAT_SCALE_DAMAGE) ? rule.damage_multiplier : 1.0;
    const double raw = input.attack * scale * (critical ? rule.critical_multiplier : 1.0);
    if (raw > std::numeric_limits<float>::max()) return COMBAT_OVERFLOW;
    out = {static_cast<float>(raw), critical ? 1u : 0u};
    return COMBAT_OK;
}
}

[[nodiscard]] inline Error calculate_damage(const Rule& rule, const DamageInput& input, DamageResult& out) noexcept {
    if (!valid_rule(rule) || !detail::valid_damage(input)) return COMBAT_INVALID_ARGUMENT;
    return detail::damage(rule, input, out);
}
}
