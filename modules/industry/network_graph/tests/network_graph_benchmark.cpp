#include "gamekit/network_graph/network_graph.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <iostream>
#include <utility>

int main() {
    using namespace gamekit::network_graph;
    constexpr NodeId side = 64;
    NetworkGraphConfig grid;
    EdgeId id = 0;
    for (NodeId node = 1; node <= side * side; ++node) {
        grid.nodes.push_back(node);
        if (node > side) grid.edges.push_back({++id, node - side, node, 1, 10});
        if ((node - 1) % side != 0) grid.edges.push_back({++id, node - 1, node, 1, 5});
    }
    NetworkGraph graph;
    if (!graph.apply_config(std::move(grid))) return 1;
    std::array<double, 100> times{};
    for (auto& ms : times) {
        const auto start = std::chrono::steady_clock::now();
        const auto path = graph.shortest_path(1, side * side, 5);
        ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        if (!path || path->cost != 2 * (side - 1) || path->edges.size() != 2 * (side - 1)
            || path->bottleneck != 5 || !graph.is_current(*path)) return 1;
    }
    std::sort(times.begin(), times.end());
    std::cout << "nodes=" << side * side << " edges=" << id << " queries=" << times.size()
              << " p50_ms=" << times[49] << " p95_ms=" << times[94] << " p99_ms=" << times[98] << '\n';
}
