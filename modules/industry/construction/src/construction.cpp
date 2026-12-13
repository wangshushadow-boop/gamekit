#include "gamekit/construction/construction.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <set>

namespace gamekit::construction {
namespace {

bool valid(Position p) {
    return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z);
}

Position socket_position(Position origin, Position offset) {
    return {origin.x + offset.x, origin.y + offset.y, origin.z + offset.z};
}

bool same_coordinate(double a, double b) {
    // 只容许插槽加减带来的舍入误差，尺度下限为一米。
    const auto scale = std::max({1.0, std::abs(a), std::abs(b)});
    return std::abs(a - b) <= 4 * std::numeric_limits<double>::epsilon() * scale;
}

bool same_point(Position a, Position b) {
    return same_coordinate(a.x, b.x) && same_coordinate(a.y, b.y) && same_coordinate(a.z, b.z);
}

} // namespace

bool Structure::validate_config(const ConstructionConfig& config) const noexcept {
    return std::isfinite(config.tolerance) && config.tolerance >= 0;
}

bool Structure::apply_config(ConstructionConfig config) noexcept {
    if (!validate_config(config)) return false;
    config_ = config;
    return true;
}

bool Structure::insert_part(PartId id, Part part) {
    if (!id || !valid(part.position)) return false;
    for (const auto& socket : part.sockets)
        if (!socket.kind || !valid(socket_position(part.position, socket.offset))) return false;
    const auto [it, inserted] = parts_.emplace(id, std::move(part));
    if (!inserted) return false;
    for (const auto& target : it->second.supports)
        children_.emplace(std::pair{target.parent, target.socket}, id);
    return true;
}

bool Structure::add_foundation(PartId id, Position position, std::vector<Socket> sockets) {
    return insert_part(id, {position, std::move(sockets), true, {}});
}

std::optional<Position> Structure::checked_origin(const std::vector<Connection>& targets,
                                                  std::optional<Position> origin) const {
    if (targets.empty()) return std::nullopt;
    std::set<std::pair<PartId, std::uint32_t>> used;
    for (const auto& target : targets) {
        const auto parent = parts_.find(target.parent);
        if (parent == parts_.end() || target.socket >= parent->second.sockets.size()) return std::nullopt;
        const auto& socket = parent->second.sockets[target.socket];
        const auto key = std::pair{target.parent, target.socket};
        if (socket.kind != target.kind || children_.contains(key) || !used.insert(key).second)
            return std::nullopt;

        // 容差只用于拟放置位置，各支点必须能同时对齐。
        const auto p = socket_position(parent->second.position, socket.offset);
        const auto d = target.offset;
        const Position candidate{p.x - d.x, p.y - d.y, p.z - d.z};
        if (!valid(candidate)) return std::nullopt;
        if (!origin) origin = candidate;
        else if (!same_point(*origin, candidate)) return std::nullopt;
    }
    return origin;
}

std::optional<Position> Structure::snap(const std::vector<Connection>& targets, Position proposed) const {
    if (!valid(proposed)) return std::nullopt;
    const auto origin = checked_origin(targets, std::nullopt);
    if (!origin) return std::nullopt;
    const auto distance = std::hypot(origin->x - proposed.x, origin->y - proposed.y, origin->z - proposed.z);
    if (distance <= config_.tolerance || same_point(*origin, proposed)) return origin;
    return std::nullopt;
}

bool Structure::connect(PartId id, std::vector<Connection> targets, Position proposed,
                        std::vector<Socket> sockets) {
    const auto position = snap(targets, proposed);
    return position && insert_part(id, {*position, std::move(sockets), false, std::move(targets)});
}

std::vector<Connection> Structure::supports(PartId id) const {
    const auto it = parts_.find(id);
    if (it == parts_.end()) return {};
    return it->second.supports;
}

std::optional<RemovalPlan> Structure::preview_removal(std::vector<PartId> ids) const {
    if (ids.empty()) return std::nullopt;
    std::sort(ids.begin(), ids.end());
    if (std::adjacent_find(ids.begin(), ids.end()) != ids.end()) return std::nullopt;
    for (const auto id : ids)
        if (!parts_.contains(id)) return std::nullopt;

    // 支撑图无环。逐条扣除失效连接，只有最后一条支撑消失时才向子构件传播。
    RemovalPlan plan{std::move(ids), {}, {}};
    auto pending = plan.requested;
    std::map<PartId, std::size_t> lost;
    while (!pending.empty()) {
        const auto parent = pending.back();
        pending.pop_back();
        auto it = children_.lower_bound({parent, 0});
        for (; it != children_.end() && it->first.first == parent; ++it) {
            const auto child = it->second;
            if (std::binary_search(plan.requested.begin(), plan.requested.end(), child)) continue;
            if (++lost[child] == parts_.at(child).supports.size()) pending.push_back(child);
        }
    }
    for (const auto& [id, count] : lost) {
        if (count == parts_.at(id).supports.size()) plan.unsupported.push_back(id);
        else plan.retained.push_back(id);
    }
    return plan;
}

bool Structure::remove(const RemovalPlan& plan) {
    if (preview_removal(plan.requested) != plan) return false;
    for (const auto& ids : {&plan.requested, &plan.unsupported}) {
        for (const auto id : *ids) {
            for (const auto& link : parts_.at(id).supports) children_.erase({link.parent, link.socket});
            parts_.erase(id);
        }
    }
    // 保留构件只断开失效支点，其余插槽继续独占。
    for (const auto id : plan.retained) {
        std::erase_if(parts_.at(id).supports, [this](const Connection& link) {
            if (parts_.contains(link.parent)) return false;
            children_.erase({link.parent, link.socket});
            return true;
        });
    }
    return true;
}

bool Structure::restore(StructureSnapshot snapshot) {
    Structure restored;
    std::multimap<PartId, PartId> children;
    std::map<PartId, std::size_t> remaining;
    std::vector<PartId> pending;
    for (auto& [id, part] : snapshot) {
        if (part.foundation != part.supports.empty()) return false;
        if (part.foundation) {
            if (!restored.add_foundation(id, part.position, std::move(part.sockets))) return false;
            pending.push_back(id);
        } else {
            remaining.emplace(id, part.supports.size());
            for (const auto& link : part.supports) children.emplace(link.parent, id);
        }
    }
    // 全部父构件就绪后才重连。缺失支点或环路都会留下未处理的记录。
    while (!pending.empty()) {
        auto [first, last] = children.equal_range(pending.back());
        pending.pop_back();
        for (auto it = first; it != last; ++it) {
            const auto id = it->second;
            if (--remaining.at(id) != 0) continue;
            auto& part = snapshot.at(id);
            // 首个支点可能已拆除，按存档原点校验所有剩余接头，避免恢复时发生位移。
            if (!restored.checked_origin(part.supports, part.position) || !restored.insert_part(id, std::move(part)))
                return false;
            pending.push_back(id);
        }
    }
    if (restored.parts_.size() != snapshot.size()) return false;
    parts_ = std::move(restored.parts_);
    children_ = std::move(restored.children_);
    return true;
}

} // namespace gamekit::construction
