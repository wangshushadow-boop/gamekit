#include "gamekit/significance/significance.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace gamekit::significance {

void ObserverDistances::observe(double distance) noexcept {
    if (distance >= 0 && distance < nearest_) nearest_ = distance;
}

DistanceBands::DistanceBands(double near_distance, double far_distance, double hysteresis,
                             double protected_radius) {
    if (!apply_config({near_distance, far_distance, hysteresis, protected_radius})) {
        throw std::invalid_argument("invalid significance distance bands");
    }
}

std::optional<DistanceBands::Thresholds> DistanceBands::make_thresholds(
    const DistanceBandsConfig& config) noexcept {
    const auto& [near_distance, far_distance, hysteresis, protected_radius] = config;
    if (!(near_distance > 0 && hysteresis >= 0 && far_distance > near_distance + hysteresis &&
          protected_radius >= 0)) return std::nullopt;
    const double near_enter = std::max(near_distance, protected_radius);
    const double near_exit = near_enter + hysteresis;
    const double far_enter = std::max(far_distance, near_exit);
    const double far_exit = far_enter + hysteresis;
    if (!std::isfinite(far_exit)) return std::nullopt;
    return Thresholds{near_enter, near_exit, far_enter, far_exit};
}

bool DistanceBands::validate_config(const DistanceBandsConfig& config) const noexcept {
    return make_thresholds(config).has_value();
}

bool DistanceBands::apply_config(DistanceBandsConfig config) noexcept {
    const auto thresholds = make_thresholds(config);
    if (!thresholds) return false;
    // 保护半径可能覆盖原始近界和远界，保留原值供下次调整。
    config_ = config;
    thresholds_ = *thresholds;
    return true;
}

Level DistanceBands::classify(double distance, Level previous, bool force_full) const noexcept {
    if (force_full) return Level::full;
    if (!(distance >= 0)) return Level::minimal;
    // 上一轮位于某个边界内才使用退出阈值，允许一次跨过两档。
    const auto& [near_enter, near_exit, far_enter, far_exit] = thresholds_;
    if (distance <= (previous == Level::full ? near_exit : near_enter)) return Level::full;
    if (distance <= (previous <= Level::reduced ? far_exit : far_enter)) return Level::reduced;
    return Level::minimal;
}

std::uint32_t UpdateRates::recommended_hz(Level level) const noexcept {
    if (level == Level::full) return full_hz;
    if (level == Level::reduced) return reduced_hz;
    return minimal_hz;
}

}
