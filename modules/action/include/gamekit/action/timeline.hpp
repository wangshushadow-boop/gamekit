#pragma once

#include "gamekit/action/types.hpp"
#include <cmath>
#include <limits>

namespace gamekit::action {
class Timeline {
public:
    struct Snapshot {
        ActionId id = 0;
        std::uint64_t serial = 0;
        double duration = 0;
        double elapsed = 0;
    };

    [[nodiscard]] ActionId id() const noexcept { return state_.id; }
    [[nodiscard]] std::uint64_t serial() const noexcept { return state_.serial; }
    [[nodiscard]] double duration() const noexcept { return state_.duration; }
    [[nodiscard]] double elapsed() const noexcept { return state_.elapsed; }
    [[nodiscard]] double remaining() const noexcept { return duration() - elapsed(); }
    [[nodiscard]] bool active() const noexcept { return id() != 0; }
    [[nodiscard]] double progress() const noexcept { return active() ? elapsed() / duration() : 0; }
    [[nodiscard]] bool complete() const noexcept { return active() && remaining() <= time_epsilon; }

    [[nodiscard]] bool can_start(ActionId action, double seconds) const noexcept {
        return !active() && serial() != std::numeric_limits<std::uint64_t>::max() &&
               action != 0 && std::isfinite(seconds) && seconds > time_epsilon;
    }

    bool start(ActionId action, double seconds) noexcept {
        if (!can_start(action, seconds)) return false;
        state_ = {action, serial() + 1, seconds, 0};
        return true;
    }

    void advance(double dt, bool paused = false) noexcept {
        if (!active() || paused || !std::isfinite(dt) || dt <= 0) return;
        state_.elapsed = dt >= remaining() - time_epsilon ? duration() : elapsed() + dt;
    }

    // 保留完成帧供宿主结算。结束时保留序号，下一次启动产生新实例。
    bool finish() noexcept {
        if (!complete()) return false;
        cancel();
        return true;
    }

    void cancel() noexcept { state_ = {0, serial(), 0, 0}; }

    [[nodiscard]] Snapshot capture() const noexcept { return state_; }

    bool restore(Snapshot point) noexcept {
        if (!std::isfinite(point.duration) || !std::isfinite(point.elapsed) ||
            point.elapsed < 0 || point.elapsed > point.duration) return false;
        if (point.id == 0) {
            if (point.duration != 0) return false;
        } else if (point.serial == 0 || point.duration <= time_epsilon) {
            return false;
        }
        state_ = point;
        return true;
    }

    bool rewind(Snapshot point) noexcept {
        return active() && point.id == id() && point.serial == serial() &&
               point.duration == duration() && point.elapsed <= elapsed() && restore(point);
    }

private:
    Snapshot state_{};
};
}
