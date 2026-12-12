#include "gamekit/significance/significance.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace gamekit::significance {

void ObserverDistances::observe(double distance) noexcept {
    if (distance >= 0 && distance < nearest_) nearest_ = distance;
}

DistanceBands::DistanceBands(double near_distance, double far_distance, double hysteresis,
                             double protected_radius)
    : near_enter_(std::max(near_distance, protected_radius)),
      near_exit_(near_enter_ + hysteresis),
      far_enter_(std::max(far_distance, near_exit_)),
      far_exit_(far_enter_ + hysteresis) {
    if (!(near_distance > 0 && hysteresis >= 0 && far_distance > near_distance + hysteresis &&
          protected_radius >= 0 && std::isfinite(far_exit_))) {
        throw std::invalid_argument("invalid significance distance bands");
    }
}

Level DistanceBands::classify(double distance, Level previous, bool force_full) const noexcept {
    if (force_full) return Level::full;
    if (!(distance >= 0)) return Level::minimal;
    // 上一轮位于某个边界内才使用退出阈值，允许一次跨过两档。
    if (distance <= (previous == Level::full ? near_exit_ : near_enter_)) return Level::full;
    if (distance <= (previous <= Level::reduced ? far_exit_ : far_enter_)) return Level::reduced;
    return Level::minimal;
}

std::uint32_t UpdateRates::recommended_hz(Level level) const noexcept {
    if (level == Level::full) return full_hz;
    if (level == Level::reduced) return reduced_hz;
    return minimal_hz;
}

}
