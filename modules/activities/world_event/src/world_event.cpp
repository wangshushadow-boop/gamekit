#include "gamekit/world_event/world_event.hpp"
#include <algorithm>
#include <functional>
#include <stdexcept>
#include <utility>

namespace gamekit::world_event {
namespace {

bool valid_schedule(const Schedule& schedule) noexcept {
    const auto& starts = schedule.phase_starts;
    return schedule.event_id && !starts.empty() && starts.back() < schedule.ends_at &&
           std::adjacent_find(starts.begin(), starts.end(), std::greater_equal<>{}) == starts.end();
}

} // namespace

WorldEvent::WorldEvent(Schedule schedule) : state_{std::move(schedule), std::nullopt} {
    if (!valid_schedule(state_.schedule)) {
        throw std::invalid_argument("invalid world event schedule");
    }
}

bool WorldEvent::validate_config(const Schedule& schedule) const noexcept {
    if (schedule.event_id != state_.schedule.event_id || !valid_schedule(schedule)) return false;
    if (!state_.now) return true;
    if (ended()) return schedule == state_.schedule;
    if (schedule.ends_at <= *state_.now) return false;

    // 截至当前刻度，新排期必须恰好包含已通知的阶段，不能回填或抹去边界。
    const auto& starts = schedule.phase_starts;
    const auto& previous = state_.schedule.phase_starts;
    return std::equal(starts.begin(), std::upper_bound(starts.begin(), starts.end(), *state_.now),
                      previous.begin(), previous.begin() + state_.entered_phases);
}

bool WorldEvent::apply_config(Schedule schedule) {
    if (!validate_config(schedule)) return false;
    state_.schedule = std::move(schedule);
    return true;
}

bool WorldEvent::ended() const noexcept {
    return state_.now && *state_.now >= state_.schedule.ends_at;
}

std::size_t WorldEvent::phase() const noexcept {
    return ended() ? 0 : state_.entered_phases;
}

std::optional<std::vector<Transition>> WorldEvent::advance(Tick now) {
    if (state_.now && now < *state_.now) return std::nullopt;
    const auto& starts = state_.schedule.phase_starts;
    std::vector<Transition> changes;
    // 先收集所有跨过的边界，再提交游标，避免分配失败时遗漏通知。
    auto next = state_.entered_phases;
    while (next < starts.size() && starts[next] <= now) {
        const auto kind = next == 0 ? TransitionKind::started : TransitionKind::phase_changed;
        changes.push_back({kind, starts[next], next + 1});
        ++next;
    }
    if (!ended() && now >= state_.schedule.ends_at) {
        changes.push_back({TransitionKind::ended, state_.schedule.ends_at, 0});
    }
    state_.entered_phases = next;
    state_.now = now;
    return changes;
}

bool WorldEvent::restore(const EventSnapshot& snapshot) {
    if (snapshot.schedule != state_.schedule) return false;
    const auto& starts = state_.schedule.phase_starts;
    const auto entered = snapshot.now
        ? static_cast<std::size_t>(std::upper_bound(starts.begin(), starts.end(), *snapshot.now) - starts.begin())
        : 0;
    if (snapshot.entered_phases != entered) return false;
    state_.entered_phases = entered;
    state_.now = snapshot.now;
    return true;
}

} // namespace gamekit::world_event
