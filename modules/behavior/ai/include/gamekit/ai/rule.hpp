#pragma once

#include "types.hpp"
#include <cmath>

namespace gamekit::ai {
namespace detail {
inline constexpr std::uint32_t candidate_flags = AI_VISIBLE | AI_REACHABLE | AI_ALIVE | AI_HOSTILE;

inline bool nonnegative(float value) noexcept {
    return std::isfinite(value) && value >= 0;
}

inline bool matches_flags(std::uint32_t flags, std::uint32_t required, std::uint32_t excluded) noexcept {
    return (flags & required) == required && !(flags & excluded);
}
}

[[nodiscard]] inline bool valid_rule(const Rule& rule) noexcept {
    return rule.targeting <= AI_HIGHEST_THREAT && std::isfinite(rule.radius_m) && rule.radius_m > 0 &&
           rule.half_angle_deg >= 0 && rule.half_angle_deg <= 180 &&
           detail::nonnegative(rule.distance_weight) && detail::nonnegative(rule.threat_weight) &&
           detail::nonnegative(rule.priority_weight) &&
           !((rule.required_flags | rule.excluded_flags) & ~detail::candidate_flags) &&
           !(rule.required_flags & rule.excluded_flags);
}

// 行为标记由宿主定义，与候选的感知标记相互独立。
[[nodiscard]] inline bool valid_behavior(const Behavior& behavior) noexcept {
    return behavior.action != 0 && behavior.target <= AI_TARGET_FAR &&
           !(behavior.required_flags & behavior.excluded_flags) && std::isfinite(behavior.score);
}
}
