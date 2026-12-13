#include "gamekit/environment/environment.hpp"
#include <cmath>

namespace gamekit::environment {

std::optional<Exposure> calculate_exposure(SafeRange range, std::span<const Interval> intervals) noexcept {
    if (!std::isfinite(range.minimum) || !std::isfinite(range.maximum) || range.minimum > range.maximum) {
        return std::nullopt;
    }

    Exposure total{};
    for (const auto& [value, duration_s] : intervals) {
        if (!std::isfinite(value) || !std::isfinite(duration_s) || duration_s < 0) return std::nullopt;
        // 零时长不产生暴露，跳过极端读数之间可能溢出的减法。
        if (duration_s == 0) continue;
        if (value < range.minimum) {
            total.below += (range.minimum - value) * duration_s;
        } else if (value > range.maximum) {
            total.above += (value - range.maximum) * duration_s;
        }
    }
    if (!std::isfinite(total.below) || !std::isfinite(total.above)) return std::nullopt;
    return total;
}

} // namespace gamekit::environment
