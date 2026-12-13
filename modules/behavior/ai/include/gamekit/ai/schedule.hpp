#pragma once

#include "utility.hpp"
#include <utility>
#include <vector>

namespace gamekit::ai {
struct ScheduleConfig {
    std::uint64_t period_ticks = 1;
    std::vector<ScheduleWindow> windows;
};

namespace detail {
inline bool valid_schedule(std::uint64_t period, std::span<const ScheduleWindow> windows) noexcept {
    if (!period) return false;
    for (const auto& window : windows) {
        if (window.start_tick >= period || window.end_tick > period || window.start_tick == window.end_tick ||
            !window.action || !std::isfinite(window.score)) return false;
    }
    return true;
}

inline Error match_schedule(std::uint64_t period, std::span<const ScheduleWindow> windows,
                            std::uint64_t now, const ActionOverride* order, std::uint32_t& out) noexcept {
    // 先按绝对刻度检查临时指令，到期后直接查询当前时段。
    if (order) {
        if (!order->action || order->start_tick >= order->end_tick) return AI_INVALID_ARGUMENT;
        if (order->start_tick <= now && now < order->end_tick) {
            out = order->action;
            return AI_OK;
        }
    }

    const auto tick = now % period;
    Ranking best;
    for (const auto& window : windows) {
        // 跨周期窗口由周期末尾和开头两段组成，避免对大刻度做加法。
        const bool started = tick >= window.start_tick;
        const bool before_end = tick < window.end_tick;
        if (window.start_tick < window.end_tick ? started && before_end : started || before_end)
            best.consider(window.action, window.score);
    }
    out = static_cast<std::uint32_t>(best.id);
    return AI_OK;
}
}

// 仅持有校验后的时段定义，时钟和临时指令都由宿主在查询时提供。
class Schedule {
public:
    [[nodiscard]] ScheduleConfig config() const { return config_; }

    [[nodiscard]] static bool validate_config(const ScheduleConfig& config) noexcept {
        return detail::valid_schedule(config.period_ticks, config.windows);
    }

    [[nodiscard]] bool apply_config(ScheduleConfig config) {
        if (!validate_config(config)) return false;
        config_ = std::move(config);
        return true;
    }

    [[nodiscard]] Error match(std::uint64_t now_tick, const ActionOverride* order, std::uint32_t& out) const noexcept {
        return detail::match_schedule(config_.period_ticks, config_.windows, now_tick, order, out);
    }

private:
    ScheduleConfig config_;
};
}
