#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace gamekit::world_event {

using Tick = std::uint64_t;

struct Schedule {
    std::uint64_t event_id;
    std::vector<Tick> phase_starts;
    Tick ends_at;
    bool operator==(const Schedule&) const = default;
};

enum class TransitionKind { started, phase_changed, ended };

struct Transition {
    TransitionKind kind;
    Tick tick;
    std::size_t phase; // 进入的阶段从 1 开始，结束时为 0。
    bool operator==(const Transition&) const = default;
};

struct EventSnapshot {
    Schedule schedule;
    std::optional<Tick> now;
    std::size_t entered_phases = 0;
    bool operator==(const EventSnapshot&) const = default;
};

class WorldEvent {
public:
    explicit WorldEvent(Schedule schedule);
    // 仅允许调整未来边界，活动编号和已通知的边界保持不变。
    [[nodiscard]] Schedule config() const { return state_.schedule; }
    [[nodiscard]] bool validate_config(const Schedule& schedule) const noexcept;
    [[nodiscard]] bool apply_config(Schedule schedule);
    // 宿主串行提供绝对刻度。倒退返回空值，重复推进返回空列表。
    [[nodiscard]] std::optional<std::vector<Transition>> advance(Tick now);
    [[nodiscard]] std::size_t phase() const noexcept;
    [[nodiscard]] bool ended() const noexcept;
    [[nodiscard]] EventSnapshot capture() const { return state_; }
    [[nodiscard]] bool restore(const EventSnapshot& snapshot);

private:
    EventSnapshot state_;
};

} // namespace gamekit::world_event
