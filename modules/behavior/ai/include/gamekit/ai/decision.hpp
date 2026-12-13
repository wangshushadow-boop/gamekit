#pragma once

#include "targeting.hpp"
#include <algorithm>

namespace gamekit::ai {
namespace detail {
inline bool valid_policy(const Rule& rule, std::span<const Behavior> behaviors) noexcept {
    return valid_rule(rule) && std::ranges::all_of(behaviors, valid_behavior);
}

inline bool matches_target(std::uint32_t condition, bool present, bool in_range) noexcept {
    switch (condition) {
    case AI_TARGET_ANY:     return true;
    case AI_TARGET_NONE:    return !present;
    case AI_TARGET_PRESENT: return present;
    case AI_TARGET_NEAR:    return present && in_range;
    case AI_TARGET_FAR:     return present && !in_range;
    default:                return false;
    }
}

// 共享规则和行为表在入口校验。每行只读取自己的候选区间。
inline Intent decide_row(const Rule& rule, const DecisionInput& input,
                         std::span<const Candidate> candidates, std::span<const Behavior> behaviors) noexcept {
    Intent intent{};
    if (!nonnegative(input.near_range_m) || input.candidate_offset > candidates.size() ||
        input.candidate_count > candidates.size() - input.candidate_offset) {
        intent.error = AI_INVALID_ARGUMENT;
        return intent;
    }
    const auto range = candidates.subspan(input.candidate_offset, input.candidate_count);
    TargetResult target{};
    intent.error = select_valid_rule(rule, range, target);
    if (intent.error != AI_OK) return intent;

    const bool present = target.id != 0;
    const bool in_range = present && range[target.index].distance_m <= input.near_range_m;
    Ranking best;
    for (const auto& behavior : behaviors) {
        if (matches_flags(input.flags, behavior.required_flags, behavior.excluded_flags) &&
            matches_target(behavior.target, present, in_range))
            best.consider(behavior.action, behavior.score);
    }
    intent.target_id = target.id;
    intent.score = target.score;
    intent.action = static_cast<std::uint32_t>(best.id);
    return intent;
}
}

[[nodiscard]] inline Error decide(const Rule& rule, const DecisionInput& input,
                                  std::span<const Candidate> candidates, std::span<const Behavior> behaviors,
                                  Intent& out) noexcept {
    if (!detail::valid_policy(rule, behaviors)) {
        out = {};
        out.error = AI_INVALID_ARGUMENT;
    } else {
        out = detail::decide_row(rule, input, candidates, behaviors);
    }
    return out.error;
}

[[nodiscard]] inline Error decide_batch(const Rule& rule, std::span<const DecisionInput> inputs,
                                        std::span<const Candidate> candidates, std::span<const Behavior> behaviors,
                                        std::span<Intent> out) noexcept {
    if (inputs.size() != out.size() || !detail::valid_policy(rule, behaviors)) return AI_INVALID_ARGUMENT;
    for (std::size_t i = 0; i < inputs.size(); ++i)
        out[i] = detail::decide_row(rule, inputs[i], candidates, behaviors);
    return AI_OK;
}
}
