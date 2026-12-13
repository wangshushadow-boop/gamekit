#include "gamekit/network_graph/network_graph.hpp"

#include <algorithm>
#include <functional>
#include <limits>
#include <queue>
#include <set>
#include <utility>

namespace gamekit::network_graph {

bool NetworkGraph::validate_config(const NetworkGraphConfig& config) const {
    const std::set<NodeId> nodes(config.nodes.begin(), config.nodes.end());
    if (nodes.contains(0) || nodes.size() != config.nodes.size()) return false;
    std::set<EdgeId> edges;
    for (const auto& edge : config.edges) {
        if (edge.id == 0 || !edges.insert(edge.id).second || edge.from == edge.to ||
            !nodes.contains(edge.from) || !nodes.contains(edge.to) ||
            edge.cost < 0 || edge.capacity < 0) return false;
    }
    return true;
}

bool NetworkGraph::apply_config(NetworkGraphConfig config) {
    if (config == config_) return true;
    if (!validate_config(config)) return false;

    // 两端都建索引，弱连通和有向寻路共用。先建完整候选，再提交图和版本。
    decltype(incident_) incident;
    for (const auto node : config.nodes) incident.try_emplace(node);
    for (std::size_t i = 0; i < config.edges.size(); ++i) {
        const auto& edge = config.edges[i];
        incident.at(edge.from).push_back(i);
        incident.at(edge.to).push_back(i);
    }
    for (auto& [node, indices] : incident) {
        std::sort(indices.begin(), indices.end(), [&](auto a, auto b) {
            return config.edges[a].id < config.edges[b].id;
        });
    }
    revision_ = std::make_shared<Path::Revision>();
    config_ = std::move(config);
    incident_ = std::move(incident);
    return true;
}

bool NetworkGraph::restore(NetworkGraphConfig snapshot) {
    return apply_config(std::move(snapshot));
}

bool NetworkGraph::set_open(EdgeId edge, bool open) {
    const auto it = std::ranges::find(config_.edges, edge, &Edge::id);
    if (it == config_.edges.end()) return false;
    if (it->open != open) {
        revision_ = std::make_shared<Path::Revision>();
        it->open = open;
    }
    return true;
}

std::vector<std::vector<NodeId>> NetworkGraph::weak_components() const {
    std::vector<std::vector<NodeId>> components;
    std::set<NodeId> visited;
    for (const auto& [start, indices] : incident_) {
        if (!visited.insert(start).second) continue;
        auto& nodes = components.emplace_back();
        nodes.push_back(start);
        for (std::size_t i = 0; i < nodes.size(); ++i) {
            const auto node = nodes[i];
            for (const auto index : incident_.at(node)) {
                const auto& edge = config_.edges[index];
                if (!edge.open || edge.capacity == 0) continue;
                const auto next = edge.from == node ? edge.to : edge.from;
                if (visited.insert(next).second) nodes.push_back(next);
            }
        }
        std::sort(nodes.begin(), nodes.end());
    }
    return components;
}

std::optional<Path> NetworkGraph::shortest_path(NodeId from, NodeId to, std::int64_t min_capacity) const {
    if (min_capacity <= 0 || !incident_.contains(from) || !incident_.contains(to)) return std::nullopt;

    struct Visit {
        std::int64_t cost;
        NodeId previous;
        std::size_t edge;
    };
    using Entry = std::pair<std::int64_t, NodeId>;
    std::priority_queue<Entry, std::vector<Entry>, std::greater<>> queue;
    std::map<NodeId, Visit> best;
    best[from] = {0, 0, 0};
    queue.emplace(0, from);
    while (!queue.empty()) {
        const auto [cost, node] = queue.top();
        queue.pop();
        if (cost != best.at(node).cost) continue;
        if (node == to) break;
        for (const auto index : incident_.at(node)) {
            const auto& edge = config_.edges[index];
            if (!edge.open || edge.capacity < min_capacity || (edge.directed && edge.from != node)) continue;
            if (edge.cost > std::numeric_limits<std::int64_t>::max() - cost) continue;
            const auto next = edge.from == node ? edge.to : edge.from;
            const auto total = cost + edge.cost;
            // 队列同成本时按节点编号出队，边已按编号排序。等价路径保留首次发现的前驱，避免零成本环。
            const auto found = best.find(next);
            if (found != best.end() && total >= found->second.cost) continue;
            best[next] = {total, node, index};
            queue.emplace(total, next);
        }
    }
    if (!best.contains(to)) return std::nullopt;

    Path path;
    path.revision_ = revision_;
    path.cost = best.at(to).cost;
    path.nodes.push_back(to);
    while (path.nodes.back() != from) {
        const auto& visit = best.at(path.nodes.back());
        const auto& edge = config_.edges[visit.edge];
        path.nodes.push_back(visit.previous);
        path.edges.push_back(edge.id);
        if (!path.bottleneck || edge.capacity < *path.bottleneck) path.bottleneck = edge.capacity;
    }
    std::reverse(path.nodes.begin(), path.nodes.end());
    std::reverse(path.edges.begin(), path.edges.end());
    return path;
}

} // namespace gamekit::network_graph
