#pragma once

#include "rule.hpp"

namespace gamekit::combat {
namespace detail {
inline bool valid_hit(const HitInput& input) noexcept {
    if (!roll(input.hit_roll)) return false;
    if (input.mode == COMBAT_HIT_EXTERNAL) return input.external_hit <= 1;
    return input.mode == COMBAT_HIT_GEOMETRY && nonnegative(input.distance_m) && angle(input.angle_deg);
}

inline bool hit(const Rule& rule, const HitInput& input) noexcept {
    if (!(rule.stages & COMBAT_CHECK_HIT)) return true;
    const bool contact = input.mode == COMBAT_HIT_EXTERNAL ? input.external_hit != 0
        : input.distance_m <= rule.range_m && input.angle_deg <= rule.half_angle_deg;
    return contact && input.hit_roll < rule.hit_probability;
}
}

[[nodiscard]] inline Error calculate_hit(const Rule& rule, const HitInput& input, std::uint32_t& out) noexcept {
    if (!valid_rule(rule) || !detail::valid_hit(input)) return COMBAT_INVALID_ARGUMENT;
    out = detail::hit(rule, input);
    return COMBAT_OK;
}
}
