#include "recast_world.hpp"
#include <new>
#include <utility>

namespace gamekit::navigation::recast {
Result<Route> RecastWorld::search(Point start, Point end, const Query& query) const {
    if (!workspace_) return {Error::no_mesh};
    dtQueryFilter filter;
    if (const auto e = configure_filter(query, filter); e != Error::none) return {e};
    const auto from = locate(start, query.half_extent, filter);
    if (!from) return {from.error};
    const auto to = locate(end, query.half_extent, filter);
    if (!to) return {to.error};

    Route route{from.value, to.value};
    auto& w = *workspace_;
    const auto status = w.query.findPath(route.start.polygon, route.end.polygon,
        route.start.position.data(), route.end.position.data(), &filter,
        w.corridor.data(), &route.count, static_cast<int>(w.corridor.size()));
    if (const auto e = query_error(status); e != Error::none) return {e};
    if (!route.count) return {Error::query_failed};
    route.complete = !dtStatusDetail(status, DT_PARTIAL_RESULT) &&
                     w.corridor[route.count - 1] == route.end.polygon;
    return {Error::none, route};
}

Result<bool> RecastWorld::reachable(Point start, Point end, const Query& query) const {
    const auto route = search(start, end, query);
    return {route.error, route.value.complete};
}

Result<Path> RecastWorld::find_path(Point start, Point end, const Query& query) const {
    const auto result = search(start, end, query);
    if (!result) return {result.error};
    const auto& route = result.value;
    auto& w = *workspace_;
    auto target = route.end.position;
    if (!route.complete) {
        // 非连通区域只走到最后一个可达多边形，不能把原终点拼到路径末尾。
        const auto status = w.query.closestPointOnPoly(w.corridor[route.count - 1],
            route.end.position.data(), target.data(), nullptr);
        if (const auto e = query_error(status); e != Error::none) return {e};
    }

    int count = 0;
    const auto status = w.query.findStraightPath(route.start.position.data(), target.data(),
        w.corridor.data(), route.count, w.corners.data(), nullptr, nullptr, &count,
        static_cast<int>(w.corners.size() / 3));
    if (const auto e = query_error(status); e != Error::none) return {e};
    if (!count || dtStatusDetail(status, DT_PARTIAL_RESULT)) return {Error::query_failed};

    Path path{{}, route.complete, revision()};
    try {
        path.points.reserve(count);
        for (int i = 0; i < count; ++i) {
            const auto* p = w.corners.data() + 3 * i;
            path.points.push_back({p[0], p[1], p[2]});
        }
    } catch (const std::bad_alloc&) {
        return {Error::out_of_memory};
    }
    return {Error::none, std::move(path)};
}
}
