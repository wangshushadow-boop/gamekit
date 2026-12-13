#pragma once

#include "rule.hpp"
#include <span>

namespace gamekit::ai {
namespace detail {
inline bool valid_candidate(const Candidate& candidate) noexcept {
    return candidate.id && nonnegative(candidate.distance_m) &&
           candidate.angle_deg >= 0 && candidate.angle_deg <= 180 &&
           candidate.threat >= 0 && candidate.threat <= 1 &&
           candidate.priority >= 0 && candidate.priority <= 1 &&
           !(candidate.flags & ~candidate_flags) && !candidate.reserved;
}

inline bool perceived(const Rule& rule, const Candidate& candidate) noexcept {
    return candidate.distance_m <= rule.radius_m && candidate.angle_deg <= rule.half_angle_deg &&
           matches_flags(candidate.flags, rule.required_flags, rule.excluded_flags);
}
}

[[nodiscard]] inline Error calculate_perception(const Rule& rule, std::span<const Candidate> candidates,
                                                std::span<std::uint32_t> mask) noexcept {
    if (!valid_rule(rule) || mask.size() != candidates.size()) return AI_INVALID_ARGUMENT;
    // 全部输入合法后再写掩码，避免在错误行之前留下部分结果。
    for (const auto& candidate : candidates)
        if (!detail::valid_candidate(candidate)) return AI_INVALID_ARGUMENT;
    for (std::size_t i = 0; i < candidates.size(); ++i)
        mask[i] = detail::perceived(rule, candidates[i]) ? 1u : 0u;
    return AI_OK;
}
}
