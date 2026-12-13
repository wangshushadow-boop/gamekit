#pragma once

#include "spatial_api.h"
#include <cmath>
#include <cstdint>
#include <numbers>
#include <span>

namespace gamekit::spatial {
using TargetQuery = spatial_target_query;
using TargetCandidate = spatial_target_candidate;

// 宿主提供已选出的候选。形状筛选独立于网格，不访问场景或实体状态。
[[nodiscard]] inline spatial_error query_targets(const TargetQuery& query,
                                                 std::span<const TargetCandidate> candidates,
                                                 std::span<std::uint32_t> mask) noexcept {
    if (mask.size() != candidates.size() ||
        (query.shape != SPATIAL_TARGET_CIRCLE && query.shape != SPATIAL_TARGET_SECTOR) ||
        !std::isfinite(query.origin_x) || !std::isfinite(query.origin_z) ||
        !std::isfinite(query.radius_m) || query.radius_m < 0) return SPATIAL_INVALID_ARGUMENT;

    const bool sector = query.shape == SPATIAL_TARGET_SECTOR;
    double fx = 0, fz = 0, cos_limit = 0;
    if (sector) {
        const double length = std::hypot(double(query.forward_x), double(query.forward_z));
        if (!std::isfinite(length) || length == 0 || !std::isfinite(query.half_angle_deg) ||
            query.half_angle_deg < 0 || query.half_angle_deg > 180) return SPATIAL_INVALID_ARGUMENT;
        fx = query.forward_x / length;
        fz = query.forward_z / length;
        cos_limit = std::cos(query.half_angle_deg * std::numbers::pi / 180.0);
    }
    for (const auto& candidate : candidates) {
        if (!candidate.id || !std::isfinite(candidate.x) || !std::isfinite(candidate.z))
            return SPATIAL_INVALID_ARGUMENT;
    }

    const double radius2 = double(query.radius_m) * query.radius_m;
    for (std::size_t i = 0; i < candidates.size(); ++i) {
        const double dx = double(candidates[i].x) - query.origin_x;
        const double dz = double(candidates[i].z) - query.origin_z;
        const double distance2 = dx * dx + dz * dz;
        bool inside = distance2 <= radius2;
        // 原点属于任意扇形，角度边界保留浮点容差。
        if (inside && sector && distance2 > 0 && query.half_angle_deg < 180)
            inside = (dx * fx + dz * fz) / std::sqrt(distance2) >= cos_limit - 1e-12;
        mask[i] = inside ? 1u : 0u;
    }
    return SPATIAL_OK;
}
}
