#pragma once

#include "types.hpp"
#include <cmath>
#include <span>

namespace gamekit::ai {
namespace detail {
inline double weighted_sum(std::span<const UtilityTerm> terms) noexcept {
    double sum = 0;
    for (const auto& term : terms) sum += term.value * term.weight;
    return sum;
}

// 目标、行为表和动态选项共用同分规则，负分也能入选。
struct Ranking {
    std::uint64_t id = 0;
    double score = 0;
    bool found = false;

    bool consider(std::uint64_t candidate_id, double candidate_score) noexcept {
        if (found && (candidate_score < score || (candidate_score == score && candidate_id >= id)))
            return false;
        id = candidate_id;
        score = candidate_score;
        found = true;
        return true;
    }
};
}

[[nodiscard]] inline Error score_behavior(std::span<const UtilityTerm> terms, double& out) noexcept {
    const double score = detail::weighted_sum(terms);
    if (!std::isfinite(score)) return AI_INVALID_ARGUMENT;
    out = score;
    return AI_OK;
}

[[nodiscard]] inline Error choose_action(std::span<const ActionOption> options, std::uint32_t& out) noexcept {
    detail::Ranking best;
    for (const auto& option : options) {
        if (option.enabled > 1 || !std::isfinite(option.score) || option.reserved) return AI_INVALID_ARGUMENT;
        if (!option.enabled) continue;
        if (!option.action) return AI_INVALID_ARGUMENT; // 0 保留给无可执行行为的结果。
        best.consider(option.action, option.score);
    }
    out = static_cast<std::uint32_t>(best.id);
    return AI_OK;
}
}
