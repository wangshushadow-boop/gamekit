#include "gamekit/ai/ai.hpp"
#include <cstddef>

using namespace gamekit::ai;

// WASM 适配层按固定偏移读取数值结构。
static_assert(sizeof(ai_rule) == 32 && sizeof(ai_behavior) == 20 && sizeof(ai_candidate) == 32);
static_assert(offsetof(ai_candidate, flags) == 24 && sizeof(ai_target_result) == 16);
static_assert(sizeof(ai_utility_term) == 16 && sizeof(ai_action_option) == 16);
static_assert(sizeof(ai_decision_input) == 16 && sizeof(ai_intent) == 24 && offsetof(ai_intent, error) == 12);
static_assert(sizeof(ai_vec3) == 12 && sizeof(ai_steering_input) == 20 && sizeof(ai_formation_input) == 12);

namespace {
template<class T>
std::span<T> rows(T* data, uint32_t count) noexcept {
    return count ? std::span<T>{data, count} : std::span<T>{};
}
}

extern "C" {
ai_error ai_calculate_perception(const ai_rule* rule, const ai_candidate* candidates,
                                 uint32_t count, uint32_t* mask) {
    if (!rule || (count && (!candidates || !mask))) return AI_INVALID_ARGUMENT;
    return calculate_perception(*rule, rows(candidates, count), rows(mask, count));
}

ai_error ai_select_target(const ai_rule* rule, const ai_candidate* candidates,
                          uint32_t count, ai_target_result* out) {
    if (!rule || !out || (count && !candidates)) return AI_INVALID_ARGUMENT;
    return select_target(*rule, rows(candidates, count), *out);
}

ai_error ai_score_behavior(const ai_utility_term* terms, uint32_t count, double* out) {
    if (!out || (count && !terms)) return AI_INVALID_ARGUMENT;
    return score_behavior(rows(terms, count), *out);
}

ai_error ai_choose_action(const ai_action_option* options, uint32_t count, uint32_t* out) {
    if (!out || (count && !options)) return AI_INVALID_ARGUMENT;
    return choose_action(rows(options, count), *out);
}

ai_error ai_match_schedule(uint64_t period_ticks, const ai_schedule_window* windows, uint32_t count,
                           uint64_t now_tick, const ai_action_override* order, uint32_t* out) {
    if (!out || (count && !windows)) return AI_INVALID_ARGUMENT;
    const auto entries = rows(windows, count);
    if (!detail::valid_schedule(period_ticks, entries)) return AI_INVALID_ARGUMENT;
    return detail::match_schedule(period_ticks, entries, now_tick, order, *out);
}

ai_error ai_calculate_steering(const ai_steering_input* input, ai_vec3* out) {
    if (!input || !out) return AI_INVALID_ARGUMENT;
    return calculate_steering(*input, *out);
}

ai_error ai_calculate_formation(const ai_formation_input* input, ai_vec3* out, uint32_t capacity) {
    if (!input || (capacity && !out)) return AI_INVALID_ARGUMENT;
    return calculate_formation(*input, rows(out, capacity));
}

ai_error ai_decide(const ai_rule* rule, const ai_decision_input* input,
                   const ai_candidate* candidates, uint32_t candidate_count,
                   const ai_behavior* behaviors, uint32_t behavior_count, ai_intent* out) {
    if (!rule || !input || !out || (candidate_count && !candidates) || (behavior_count && !behaviors))
        return AI_INVALID_ARGUMENT;
    return decide(*rule, *input, rows(candidates, candidate_count), rows(behaviors, behavior_count), *out);
}

ai_error ai_decide_batch(const ai_rule* rule, const ai_decision_input* inputs, uint32_t count,
                         const ai_candidate* candidates, uint32_t candidate_count,
                         const ai_behavior* behaviors, uint32_t behavior_count, ai_intent* out) {
    if (!rule || (count && (!inputs || !out)) || (candidate_count && !candidates) || (behavior_count && !behaviors))
        return AI_INVALID_ARGUMENT;
    return decide_batch(*rule, rows(inputs, count), rows(candidates, candidate_count),
                        rows(behaviors, behavior_count), rows(out, count));
}
}
