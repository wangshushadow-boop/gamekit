#pragma once

#include "types.hpp"
#include <cmath>

namespace gamekit::ai {
// 只返回期望速度。方向所在的坐标系、实际运动和碰撞由宿主决定。
[[nodiscard]] inline Error calculate_steering(const SteeringInput& input, Vec3& out) noexcept {
    const auto& d = input.direction;
    if (!std::isfinite(d.x) || !std::isfinite(d.y) || !std::isfinite(d.z) ||
        !std::isfinite(input.speed_mps) || input.speed_mps < 0 || input.away > 1)
        return AI_INVALID_ARGUMENT;

    const double length = std::hypot(double(d.x), double(d.y), double(d.z));
    const double scale = length == 0 ? 0 : (input.away ? -input.speed_mps : input.speed_mps) / length;
    out = {static_cast<float>(d.x * scale), static_cast<float>(d.y * scale), static_cast<float>(d.z * scale)};
    return AI_OK;
}
}
