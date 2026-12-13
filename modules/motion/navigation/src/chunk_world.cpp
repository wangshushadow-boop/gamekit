#include "gamekit/navigation/chunk_world.hpp"
#include <algorithm>
#include <cmath>
#include <new>

namespace gamekit::navigation {
namespace {
bool finite(Point p) {
    return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z);
}

float dot(Point a, Point b) {
    return a.x*b.x + a.y*b.y + a.z*b.z;
}

Point cross(Point a, Point b) {
    return {a.y*b.z - a.z*b.y, a.z*b.x - a.x*b.z, a.x*b.y - a.y*b.x};
}

double distance(Point a, Point b) {
    return std::hypot(double(a.x)-b.x, double(a.y)-b.y, double(a.z)-b.z);
}

bool normalize(Point& p) {
    const auto length = distance(p, {});
    if (!std::isfinite(length) || length == 0) return false;
    p = {float(p.x/length), float(p.y/length), float(p.z/length)};
    return true;
}
}

Point ChunkWorld::Chunk::local(Point p) const {
    const auto o = frame.origin;
    const Point delta{p.x-o.x, p.y-o.y, p.z-o.z};
    return {dot(delta,frame.x_axis), dot(delta,frame.up), dot(delta,z_axis)};
}

Point ChunkWorld::Chunk::global(Point p) const {
    const auto& [o,y,x] = frame;
    return {o.x + x.x*p.x + y.x*p.y + z_axis.x*p.z,
            o.y + x.y*p.x + y.y*p.y + z_axis.y*p.z,
            o.z + x.z*p.x + y.z*p.y + z_axis.z*p.z};
}

Error ChunkWorld::rebuild(ChunkId id, LocalFrame frame, Geometry geometry,
                          const BuildConfig& config) try {
    if (!finite(frame.origin) || !normalize(frame.up) || !normalize(frame.x_axis))
        return Error::invalid_argument;
    // 将 X 轴投到切平面，保持宿主给出的上方向，拒绝近似平行的轴。
    auto z = cross(frame.x_axis, frame.up);
    if (dot(z,z) < 1e-10f || !normalize(z)) return Error::invalid_argument;
    frame.x_axis = cross(frame.up, z);
    Chunk candidate{frame, z, make_world()};
    std::vector<Point> vertices;
    vertices.reserve(geometry.vertices.size());
    for (auto p : geometry.vertices) vertices.push_back(candidate.local(p));
    const auto error = candidate.world->rebuild({vertices, geometry.triangles}, config);
    if (error != Error::none) return error;

    // 新网格就绪才替换。旧接缝的可通行性须由宿主重新确认。
    chunks_.insert_or_assign(id, std::move(candidate));
    disconnect(id);
    return Error::none;
} catch (const std::bad_alloc&) {
    return Error::out_of_memory;
}

void ChunkWorld::disconnect(ChunkId id) {
    std::erase_if(portals_, [id](const Portal& p) { return p.a == id || p.b == id; });
}

bool ChunkWorld::remove(ChunkId id) {
    if (!chunks_.erase(id)) return false;
    disconnect(id);
    return true;
}

Error ChunkWorld::connect(Portal portal) try {
    const auto radius = portal.tolerance_m;
    if (portal.a == portal.b || !finite(portal.point) || !std::isfinite(radius) || radius <= 0)
        return Error::invalid_argument;
    if (portal.a > portal.b) std::swap(portal.a, portal.b);
    for (const auto& p : portals_) {
        if (portal.a == p.a && portal.b == p.b && distance(portal.point,p.point) == 0)
            return Error::invalid_argument;
    }
    Query query;
    query.half_extent = {radius,radius,radius};
    for (auto id : {portal.a, portal.b}) {
        if (!chunks_.contains(id)) return Error::no_mesh;
        const auto& chunk = chunks_.at(id);
        const auto point = chunk.local(portal.point);
        const auto hit = chunk.world->nearest_point(point, query);
        if (!hit) return hit.error;
        if (distance(hit.value, point) > radius) return Error::no_polygon;
    }
    portals_.push_back(portal);
    return Error::none;
} catch (const std::bad_alloc&) {
    return Error::out_of_memory;
}

bool ChunkWorld::is_current(const ChunkPath& path) const noexcept {
    for (const auto& segment : path.segments) {
        const auto it = chunks_.find(segment.chunk);
        if (it == chunks_.end() || !it->second.world->is_current(segment.path)) return false;
    }
    return !path.segments.empty();
}

Result<ChunkPath> ChunkWorld::find_path(ChunkPoint start, ChunkPoint end, const Query& query) const try {
    if (!chunks_.contains(start.chunk) || !chunks_.contains(end.chunk)) return {Error::no_mesh};
    if (!finite(start.point) || !finite(end.point)) return {Error::invalid_argument};
    const auto& first = chunks_.at(start.chunk);
    const auto& last = chunks_.at(end.chunk);
    const auto source = first.world->nearest_point(first.local(start.point), query);
    if (!source) return {source.error};
    const auto target = last.world->nearest_point(last.local(end.point), query);
    if (!target) return {target.error};
    const auto goal = last.global(target.value);

    // 状态是有方向的接缝入口。相同块的不同入口可能位于互不连通的岛上。
    struct Entry {
        ChunkId id;
        Point local;
        std::size_t parent;
        Path approach;
    };
    std::vector<Entry> queue{{start.chunk, source.value, 0, {}}};
    std::vector<bool> visited(portals_.size()*2);
    std::size_t best = 0;
    Path tail{{source.value}, false, first.world->revision()};
    double remaining = distance(first.global(source.value), goal);
    bool complete = false;
    for (std::size_t i = 0; i < queue.size(); ++i) {
        const auto id = queue[i].id;
        const auto from = queue[i].local;
        const auto& chunk = chunks_.at(id);
        auto consider = [&](const Path& path) {
            const auto d = distance(chunk.global(path.points.back()), goal);
            if (d < remaining) {
                remaining = d;
                best = i;
                tail = path;
            }
        };
        if (i) consider({{from}, false, chunk.world->revision()});
        if (id == end.chunk) {
            auto route = chunk.world->find_path(from, target.value, query);
            if (!route) return {route.error};
            if (route.value.points.empty()) return {Error::query_failed};
            if (route.value.complete) {
                best = i;
                tail = std::move(route.value);
                complete = true;
                break;
            }
            consider(route.value);
        }
        for (std::size_t j = 0; j < portals_.size(); ++j) {
            const auto& p = portals_[j];
            if (p.a != id && p.b != id) continue;
            const auto side = j*2 + (id == p.b);
            if (visited[side]) continue;
            const auto exit = chunk.local(p.point);
            auto route = chunk.world->find_path(from, exit, query);
            if (route.error == Error::no_polygon) continue;
            if (!route) return {route.error};
            if (route.value.points.empty()) return {Error::query_failed};
            // 宽查询框不能让禁行接缝吸附到远处的地面。
            if (route.value.complete && distance(route.value.points.back(), exit) > p.tolerance_m) continue;
            consider(route.value);
            if (!route.value.complete) continue;
            const auto next_id = id == p.a ? p.b : p.a;
            const auto& next = chunks_.at(next_id);
            const auto entry = next.local(p.point);
            const auto hit = next.world->nearest_point(entry, query);
            if (hit.error == Error::no_polygon) continue;
            if (!hit) return {hit.error};
            if (distance(hit.value, entry) > p.tolerance_m) continue;
            visited[side] = true;
            queue.push_back({next_id, hit.value, i, std::move(route.value)});
        }
    }

    ChunkPath result;
    result.complete = complete;
    for (;;) {
        const auto& chunk = chunks_.at(queue[best].id);
        for (auto& point : tail.points) point = chunk.global(point);
        result.segments.push_back({queue[best].id, std::move(tail)});
        if (!best) break;
        tail = std::move(queue[best].approach);
        best = queue[best].parent;
    }
    std::ranges::reverse(result.segments);
    return {Error::none, std::move(result)};
} catch (const std::bad_alloc&) {
    return {Error::out_of_memory};
}
}
