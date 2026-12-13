#include "recast_world.hpp"
#include <algorithm>
#include <cmath>
#include <limits>

namespace gamekit::navigation::recast {
Error query_error(dtStatus status) noexcept {
    if (dtStatusDetail(status, DT_OUT_OF_MEMORY)) return Error::out_of_memory;
    if (dtStatusDetail(status, DT_BUFFER_TOO_SMALL | DT_OUT_OF_NODES)) return Error::search_limit;
    return dtStatusSucceed(status) ? Error::none : Error::query_failed;
}

Error configure_filter(const Query& query, dtQueryFilter& filter) noexcept {
    const auto [x, y, z] = query.half_extent;
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z) || x < 0 || y < 0 || z < 0)
        return Error::invalid_argument;
    filter.setIncludeFlags(query.allowed_areas);
    for (unsigned i = 0; i < area_count; ++i) {
        // 维持 Detour 使用的直线距离启发式下界。
        const auto cost = query.costs[i];
        if (!std::isfinite(cost) || cost < 1) return Error::invalid_argument;
        filter.setAreaCost(i, cost);
    }
    return Error::none;
}

namespace {
// 多边形包围盒可能与查询框相交，但投影点仍在框外。逐个过滤，避免漏掉其他有效候选。
class Nearest final : public dtPolyQuery {
public:
    Nearest(const dtNavMeshQuery& query, const float* center, const float* half)
        : query_(query), center_(center), half_(half) {}

    void process(const dtMeshTile*, dtPoly**, dtPolyRef* refs, int count) override {
        for (int i = 0; i < count; ++i) {
            Location candidate{refs[i]};
            const auto status = query_.closestPointOnPoly(refs[i], center_, candidate.position.data(), nullptr);
            if (dtStatusFailed(status)) {
                result.error = query_error(status);
                return;
            }
            double distance_sq = 0;
            for (int axis = 0; axis < 3; ++axis) {
                const double delta = double(candidate.position[axis]) - center_[axis];
                if (std::abs(delta) > half_[axis]) {
                    distance_sq = std::numeric_limits<double>::infinity();
                    break;
                }
                distance_sq += delta * delta;
            }
            if (distance_sq < best_) {
                best_ = distance_sq;
                result.value = candidate;
            }
        }
    }

    Result<Location> result;

private:
    const dtNavMeshQuery& query_;
    const float* center_;
    const float* half_;
    double best_ = std::numeric_limits<double>::infinity();
};
}

Result<Location> RecastWorld::locate(Point point, Point extent, const dtQueryFilter& filter) const {
    if (!std::isfinite(point.x) || !std::isfinite(point.y) || !std::isfinite(point.z))
        return {Error::invalid_argument};
    const auto& query = workspace_->query;
    const auto& bounds = *query.getAttachedNavMesh()->getTile(0)->header;
    const float center[]{point.x, point.y, point.z};
    const float half[]{extent.x, extent.y, extent.z};

    // 只遍历单块网格内的候选，距离始终相对原始查询点计算。
    float clipped_center[3], clipped_half[3];
    for (int i = 0; i < 3; ++i) {
        const float low = std::max(bounds.bmin[i], center[i] - half[i]);
        const float high = std::min(bounds.bmax[i], center[i] + half[i]);
        if (low > high) return {Error::no_polygon};
        clipped_center[i] = low + (high - low) * .5f;
        clipped_half[i] = std::max(high - clipped_center[i], clipped_center[i] - low);
    }
    Nearest nearest(query, center, half);
    const auto status = query.queryPolygons(clipped_center, clipped_half, &filter, &nearest);
    if (const auto e = query_error(status); e != Error::none) return {e};
    if (nearest.result && !nearest.result.value.polygon) return {Error::no_polygon};
    return nearest.result;
}

Result<Point> RecastWorld::nearest_point(Point point, const Query& query) const {
    if (!workspace_) return {Error::no_mesh};
    dtQueryFilter filter;
    if (const auto e = configure_filter(query, filter); e != Error::none) return {e};
    const auto hit = locate(point, query.half_extent, filter);
    if (!hit) return {hit.error};
    const auto& [x, y, z] = hit.value.position;
    return {Error::none, {x, y, z}};
}
}
