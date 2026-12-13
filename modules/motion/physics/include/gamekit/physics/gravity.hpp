#pragma once

#include "types.hpp"
#include <algorithm>
#include <cmath>
#include <span>
#include <stdexcept>
#include <variant>

namespace gamekit::physics {
struct UniformGravity {
    Vector acceleration;  // 米/秒²
};

struct RadialGravity {
    double strength_mps2;     // 指向球心的加速度大小
    double reference_radius_m = 0;  // 正值启用半径外的平方反比衰减
};

struct ZeroGravity {};

struct GravityField {
    std::variant<UniformGravity, RadialGravity, ZeroGravity> effect{};
    Vector center{};    // 起始中心，米
    Vector velocity{};  // 中心匀速平移，米/秒
    double radius_m = 0;      // 作用外半径，零表示全局
    double transition_m = 0;  // 从外边界向内的过渡宽度
};

namespace detail {
inline bool finite_vector(Vector v) noexcept {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

inline double gravity_weight(const GravityField& field, double distance) noexcept {
    if (field.radius_m == 0) return 1;
    if (distance > field.radius_m) return 0;
    if (field.transition_m == 0) return 1;
    const double t = std::min(1., (field.radius_m - distance) / field.transition_m);
    return t * t * (3 - 2 * t);
}
}

[[nodiscard]] inline bool validate_gravity_field(const GravityField& field) noexcept {
    if (!detail::finite_vector(field.center) || !detail::finite_vector(field.velocity) ||
        !std::isfinite(field.radius_m) || !std::isfinite(field.transition_m) ||
        field.transition_m < 0 || field.transition_m > field.radius_m) return false;
    if (auto uniform = std::get_if<UniformGravity>(&field.effect))
        return detail::finite_vector(uniform->acceleration);
    if (auto radial = std::get_if<RadialGravity>(&field.effect))
        return std::isfinite(radial->strength_mps2) && radial->strength_mps2 >= 0 &&
               std::isfinite(radial->reference_radius_m) && radial->reference_radius_m >= 0;
    return true;
}

// 位置和所有场使用同一参考系。只返回当前加速度，时间仅用于定位移动源。
[[nodiscard]] inline Vector sample_gravity(Vector position, std::span<const GravityField> fields,
                                           double elapsed_s = 0) {
    if (!detail::finite_vector(position) || !std::isfinite(elapsed_s) || elapsed_s < 0)
        throw std::invalid_argument("invalid gravity sample");
    Vector sum{};
    double suppression = 0;
    for (const auto& field : fields) {
        if (!validate_gravity_field(field)) throw std::invalid_argument("invalid gravity field");
        const Vector offset{
            field.center.x + field.velocity.x * elapsed_s - position.x,
            field.center.y + field.velocity.y * elapsed_s - position.y,
            field.center.z + field.velocity.z * elapsed_s - position.z
        };
        const double distance = std::hypot(offset.x, offset.y, offset.z);
        if (!std::isfinite(distance)) throw std::invalid_argument("gravity distance overflow");
        const double weight = detail::gravity_weight(field, distance);
        if (weight == 0) continue;

        Vector acceleration;
        if (auto uniform = std::get_if<UniformGravity>(&field.effect)) {
            acceleration = uniform->acceleration;
        } else if (auto radial = std::get_if<RadialGravity>(&field.effect)) {
            if (distance == 0) continue;  // 球心没有唯一方向
            double strength = radial->strength_mps2;
            if (radial->reference_radius_m > 0 && distance > radial->reference_radius_m) {
                const double ratio = radial->reference_radius_m / distance;
                strength *= ratio * ratio;
            }
            acceleration = {offset.x / distance * strength, offset.y / distance * strength,
                            offset.z / distance * strength};
        } else {
            // 重叠失重区取最强权重，统一作用于所有引力源。
            suppression = std::max(suppression, weight);
            continue;
        }
        sum.x += weight * acceleration.x;
        sum.y += weight * acceleration.y;
        sum.z += weight * acceleration.z;
    }
    if (!detail::finite_vector(sum)) throw std::invalid_argument("gravity acceleration overflow");
    const double scale = 1 - suppression;
    return {sum.x * scale, sum.y * scale, sum.z * scale};
}
}
