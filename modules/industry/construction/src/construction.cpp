#include "gamekit/construction/construction.hpp"
#include <cmath>

namespace gamekit::construction {
namespace {

bool valid(Position p) {
    return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z);
}

Position socket_position(Position origin, Position offset) {
    return {origin.x + offset.x, origin.y + offset.y, origin.z + offset.z};
}

bool valid_part(PartId id, Position position, const std::vector<Socket>& sockets) {
    if (!id || !valid(position)) return false;
    for (const auto& socket : sockets)
        if (!socket.kind || !valid(socket_position(position, socket.offset))) return false;
    return true;
}

} // namespace

bool Structure::add_foundation(PartId id, Position position, std::vector<Socket> sockets) {
    if (!valid_part(id, position, sockets)) return false;
    return parts_.emplace(id, Part{position, std::move(sockets), std::nullopt}).second;
}

std::optional<Position> Structure::snap(Connection target, Position proposed, double tolerance) const {
    if (!valid(proposed) || !std::isfinite(tolerance) || tolerance < 0) return std::nullopt;
    const auto parent = parts_.find(target.parent);
    if (parent == parts_.end() || target.socket >= parent->second.sockets.size()) return std::nullopt;
    const auto& socket = parent->second.sockets[target.socket];
    if (socket.kind != target.kind || children_.contains({target.parent, target.socket})) return std::nullopt;
    const auto p = socket_position(parent->second.position, socket.offset);
    const double distance = std::hypot(p.x - proposed.x, p.y - proposed.y, p.z - proposed.z);
    if (distance <= tolerance) return p;
    return std::nullopt;
}

bool Structure::connect(PartId id, Connection target, Position proposed, double tolerance,
                        std::vector<Socket> sockets) {
    const auto position = snap(target, proposed, tolerance);
    if (!position || !valid_part(id, *position, sockets)) return false;
    if (!parts_.emplace(id, Part{*position, std::move(sockets), target}).second) return false;
    children_.emplace(std::pair{target.parent, target.socket}, id);
    return true;
}

std::optional<Connection> Structure::support(PartId id) const {
    const auto it = parts_.find(id);
    return it == parts_.end() ? std::nullopt : it->second.support;
}

bool Structure::remove(PartId id) {
    const auto part = parts_.find(id);
    if (part == parts_.end()) return false;
    const auto child = children_.lower_bound({id, 0});
    if (child != children_.end() && child->first.first == id) return false;
    if (const auto link = part->second.support) children_.erase({link->parent, link->socket});
    parts_.erase(part);
    return true;
}

bool Structure::restore(StructureSnapshot snapshot) {
    Structure restored;
    std::multimap<PartId, PartId> children;
    std::vector<PartId> pending;
    for (auto& [id, part] : snapshot) {
        if (part.support) {
            children.emplace(part.support->parent, id);
        } else {
            if (!restored.add_foundation(id, part.position, std::move(part.sockets))) return false;
            pending.push_back(id);
        }
    }
    // 从地基向外重建，环路或缺失父构件的分支无法到达。
    while (!pending.empty()) {
        auto [first, last] = children.equal_range(pending.back());
        pending.pop_back();
        for (auto it = first; it != last; ++it) {
            const auto id = it->second;
            auto& part = snapshot.at(id);
            if (!restored.connect(id, *part.support, part.position, 0, std::move(part.sockets))) return false;
            pending.push_back(id);
        }
    }
    if (restored.parts_.size() != snapshot.size()) return false;
    *this = std::move(restored);
    return true;
}

} // namespace gamekit::construction
