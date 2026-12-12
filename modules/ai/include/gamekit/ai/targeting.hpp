#pragma once

#include "perception.hpp"
#include "utility.hpp"

namespace gamekit::ai {
namespace detail {
inline float target_score(const Rule& rule, const Candidate& candidate) noexcept {
    if (rule.targeting == AI_NEAREST) return 1.f - candidate.distance_m / rule.radius_m;
    if (rule.targeting == AI_HIGHEST_THREAT) return candidate.threat;

    const double total = double(rule.distance_weight) + rule.threat_weight + rule.priority_weight;
    if (total == 0) return 0;
    const UtilityTerm terms[] = {
        {1.0 - double(candidate.distance_m) / rule.radius_m, rule.distance_weight},
        {candidate.threat, rule.threat_weight},
        {candidate.priority, rule.priority_weight}
    };
    return static_cast<float>(weighted_sum(terms) / total);
}

// 选敌与决策复用相同的感知条件，无需为中间掩码分配内存。
inline Error select_valid_rule(const Rule& rule, std::span<const Candidate> candidates, TargetResult& out) noexcept {
    if (candidates.size() > UINT32_MAX) return AI_INVALID_ARGUMENT;
    Ranking best;
    TargetResult result{0, 0, UINT32_MAX};
    for (std::size_t i = 0; i < candidates.size(); ++i) {
        const auto& candidate = candidates[i];
        if (!valid_candidate(candidate)) return AI_INVALID_ARGUMENT;
        if (!perceived(rule, candidate)) continue;

        const float score = target_score(rule, candidate);
        // 最近优先直接比较原始距离，避免归一化舍入将相邻距离判为同分。
        const float rank = rule.targeting == AI_NEAREST ? -candidate.distance_m : score;
        if (best.consider(candidate.id, rank))
            result = {candidate.id, score, static_cast<std::uint32_t>(i)};
    }
    out = result;
    return AI_OK;
}
}

[[nodiscard]] inline Error select_target(const Rule& rule, std::span<const Candidate> candidates,
                                         TargetResult& out) noexcept {
    if (!valid_rule(rule)) return AI_INVALID_ARGUMENT;
    return detail::select_valid_rule(rule, candidates, out);
}
}
