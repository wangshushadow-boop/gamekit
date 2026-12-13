#pragma once

#include "types.hpp"
#include <cmath>

namespace gamekit::combat {
namespace detail {
inline bool nonnegative(float value) noexcept { return std::isfinite(value) && value >= 0; }
inline bool probability(float value) noexcept { return nonnegative(value) && value <= 1; }
inline bool roll(float value) noexcept { return value >= 0 && value < 1; }
inline bool angle(float value) noexcept { return nonnegative(value) && value <= 180; }
}

[[nodiscard]] inline bool valid_rule(const Rule& rule) noexcept {
    if (rule.stages & ~COMBAT_OFFENSE_ALL) return false;
    if (rule.defense_rule != COMBAT_ATTACK_MINUS_DEFENSE && rule.defense_rule != COMBAT_ARMOR_RATIO)
        return false;

    // 减伤阶段按配置顺序执行，同一阶段只能出现一次，零仅用于尾部填充。
    std::uint32_t seen = 0;
    bool ended = false;
    for (auto stage : rule.mitigation) {
        if (!stage) {
            ended = true;
            continue;
        }
        if (ended || stage > COMBAT_BLOCK || (seen & (1u << stage))) return false;
        seen |= 1u << stage;
    }
    return std::isfinite(rule.armor_scale) && rule.armor_scale > 0 &&
           detail::nonnegative(rule.range_m) && detail::angle(rule.half_angle_deg) &&
           detail::probability(rule.hit_probability) && detail::nonnegative(rule.damage_multiplier) &&
           detail::probability(rule.critical_rate) && std::isfinite(rule.critical_multiplier) &&
           rule.critical_multiplier >= 1;
}
}
