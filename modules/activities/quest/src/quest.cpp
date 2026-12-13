#include "gamekit/quest/quest.hpp"
#include <limits>

namespace gamekit::quest {

bool Quest::available(Tick now) const noexcept {
    if (status() == Status::active || now < state_.changed_at) return false;
    if (state_.attempt == std::numeric_limits<AttemptId>::max()) return false;
    if (state_.max_completions && completions() >= state_.max_completions) return false;
    return status() != Status::completed || now - state_.changed_at >= state_.cooldown;
}

std::optional<AttemptId> Quest::accept(Tick now) noexcept {
    if (!available(now)) return std::nullopt;
    state_.status = Status::active;
    state_.changed_at = now;
    return ++state_.attempt;
}

bool Quest::active_at(AttemptId attempt, Tick now) const noexcept {
    return status() == Status::active && attempt == state_.attempt && now >= state_.changed_at;
}

bool Quest::abandon(AttemptId attempt, Tick now) noexcept {
    if (!active_at(attempt, now)) return false;
    state_.status = Status::abandoned;
    state_.changed_at = now;
    return true;
}

bool Quest::complete(AttemptId attempt, bool conditions_met, Tick now) noexcept {
    if (!conditions_met || !active_at(attempt, now)) return false;
    state_.status = Status::completed;
    state_.changed_at = now;
    ++state_.completions;
    return true;
}

namespace {

// 调参和恢复共用历史约束，确保新规则下仍能恢复当前进度。
bool valid_history(const Quest::Snapshot& saved, const Config& config) noexcept {
    // 最后一次操作为完成时，允许该轮冷却尚未结束。
    auto elapsed_cooldowns = saved.completions;
    switch (saved.status) {
    case Status::initial:
        if (saved.attempt || saved.completions || saved.changed_at) return false;
        break;
    case Status::active:
    case Status::abandoned:
        if (saved.completions >= saved.attempt) return false;
        if (config.max_completions && saved.completions >= config.max_completions) return false;
        break;
    case Status::completed:
        if (!saved.completions || saved.completions > saved.attempt) return false;
        if (config.max_completions && saved.completions > config.max_completions) return false;
        --elapsed_cooldowns;
        break;
    default:
        return false;
    }
    return !config.cooldown || elapsed_cooldowns <= saved.changed_at / config.cooldown;
}

} // namespace

bool Quest::validate_config(const Config& config) const noexcept {
    return valid_history(state_, config);
}

bool Quest::apply_config(Config config) noexcept {
    if (!validate_config(config)) return false;
    state_.max_completions = config.max_completions;
    state_.cooldown = config.cooldown;
    return true;
}

bool Quest::restore(const Snapshot& saved) noexcept {
    if (saved.max_completions != state_.max_completions || saved.cooldown != state_.cooldown)
        return false;
    if (!valid_history(saved, config())) return false;
    state_ = saved;
    return true;
}

} // namespace gamekit::quest
