#pragma once

#include "gamekit/action/types.hpp"
#include <cmath>
#include <span>

namespace gamekit::action {
struct CancelWindow {
    CancelMask mask = 0;
    double begin_s = 0;
    double end_s = 0;
};

// 窗口按秒计，左闭右开。重叠窗口允许的操作取并集。
[[nodiscard]] inline CancelMask cancel_mask(double elapsed, std::span<const CancelWindow> windows) noexcept {
    if (!std::isfinite(elapsed) || elapsed < 0) return 0;
    CancelMask mask = 0;
    for (const auto& window : windows) {
        if (window.begin_s >= 0 && std::isfinite(window.end_s) &&
            elapsed + time_epsilon >= window.begin_s && elapsed + time_epsilon < window.end_s)
            mask |= window.mask;
    }
    return mask;
}
}
