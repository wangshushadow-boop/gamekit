#include "gamekit/network_graph/network_graph.hpp"

#include <algorithm>
#include <iostream>
#include <limits>

using namespace gamekit::network_graph;
#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << " " << #expr << '\n'; return 1; } } while (false)

int main() {
    NetworkGraph graph;
    CHECK(graph.weak_components().empty() && !graph.shortest_path(1, 1));
    CHECK(!graph.is_current(Path{}) && !graph.set_open(1, false));

    // 直达线成本低、运力小。绕行线的第二段只能正向通过。
    const NetworkGraphConfig routes{{9, 3, 1, 2},
        {{10, 1, 3, 1, 2, true}, {20, 1, 2, 3, 7}, {30, 2, 3, 4, 5, true}, {40, 3, 9, 0, 0}}};
    CHECK(graph.validate_config(routes) && graph.capture().nodes.empty());
    CHECK(graph.apply_config(routes));
    CHECK(graph.weak_components() == std::vector<std::vector<NodeId>>({{1, 2, 3}, {9}}));
    CHECK(!graph.shortest_path(3, 1) && !graph.shortest_path(3, 9) && !graph.shortest_path(1, 3, 6));
    const auto reverse = graph.shortest_path(2, 1);
    CHECK(reverse && reverse->edges == std::vector<EdgeId>{20});
    CHECK(!graph.shortest_path(0, 1) && !graph.shortest_path(1, 8) && !graph.shortest_path(8, 8));
    CHECK(!graph.shortest_path(1, 3, -1) && !graph.shortest_path(1, 3, 0));
    const auto local = graph.shortest_path(9, 9);
    CHECK(local && local->cost == 0 && local->nodes == std::vector<NodeId>{9});
    CHECK(local->edges.empty() && !local->bottleneck);
    const auto direct = graph.shortest_path(1, 3, 2);
    CHECK(direct && direct->cost == 1 && direct->bottleneck == 2 && graph.is_current(*direct));
    const auto detour = graph.shortest_path(1, 3, 5);
    CHECK(detour && detour->nodes == std::vector<NodeId>({1, 2, 3}));
    CHECK(detour->edges == std::vector<EdgeId>({20, 30}) && detour->cost == 7 && detour->bottleneck == 5);
    const auto repeated = graph.shortest_path(1, 3, 5);
    CHECK(repeated && repeated->bottleneck == 5 && graph.capture() == routes);

    // 非法改图不影响旧结果，关闭再打开也不能让失效结果重新生效。
    const auto rejects = [&](const NetworkGraphConfig& config) {
        return !graph.validate_config(config) && !graph.apply_config(config) && !graph.restore(config)
            && graph.capture() == routes && graph.is_current(*direct);
    };
    CHECK(rejects({{0}, {}}) && rejects({{1, 1}, {}}));
    CHECK(rejects({{1, 2}, {{0, 1, 2}}}) && rejects({{1, 2}, {{1, 1, 2}, {1, 2, 1}}}));
    CHECK(rejects({{1}, {{1, 1, 1}}}) && rejects({{1}, {{1, 1, 2, 0, 1, false, false}}}));
    CHECK(rejects({{1, 2}, {{1, 1, 2, -1, 1}}}) && rejects({{1, 2}, {{1, 1, 2, 1, -1}}}));
    CHECK(!graph.set_open(90, false) && graph.set_open(10, true) && graph.apply_config(routes));
    CHECK(graph.is_current(*direct) && graph.set_open(10, false) && !graph.is_current(*direct));
    const auto rerouted = graph.shortest_path(1, 3);
    CHECK(rerouted && rerouted->edges == detour->edges);
    const auto saved = graph.capture();
    NetworkGraph copy;
    CHECK(copy.restore(saved) && copy.capture() == saved);
    CHECK(graph.is_current(*rerouted) && !copy.is_current(*rerouted));
    CHECK(graph.set_open(30, false) && !graph.shortest_path(1, 3));
    CHECK(graph.weak_components() == std::vector<std::vector<NodeId>>({{1, 2}, {3}, {9}}));
    const auto copied = copy.shortest_path(1, 3);
    CHECK(copied && copied->cost == 7 && graph.set_open(10, true));
    const auto reopened = graph.shortest_path(1, 3);
    CHECK(!graph.is_current(*direct) && reopened && reopened->cost == 1);
    CHECK(graph.restore(saved) && !graph.is_current(*reopened));
    const auto restored = graph.shortest_path(1, 3);
    CHECK(restored && restored->cost == 7 && !graph.is_current(*rerouted));
    auto tuned = graph.config();
    tuned.edges[1].capacity = 1;
    tuned.edges[2].cost = 5;
    CHECK(graph.apply_config(tuned) && !graph.shortest_path(1, 3, 2));
    const auto adjusted = graph.shortest_path(1, 3);
    CHECK(adjusted && adjusted->cost == 8 && !graph.is_current(*restored) && copy.is_current(*copied));

    // 弱连通分区忽略单向边方向，最短路径只考虑允许的方向。
    CHECK(graph.apply_config({{1, 2, 3}, {{1, 2, 1, 1, 1, true}, {2, 2, 3, 1, 1, true}}}));
    CHECK(graph.weak_components() == std::vector<std::vector<NodeId>>({{1, 2, 3}}));
    CHECK(!graph.shortest_path(1, 3) && !graph.shortest_path(3, 1));

    // 已发现的直达路可以被更便宜的绕行路取代。
    CHECK(graph.apply_config({{1, 2, 3}, {{1, 1, 3, 9, 5}, {2, 1, 2, 2, 4}, {3, 2, 3, 3, 3}}}));
    const auto cheaper = graph.shortest_path(1, 3);
    CHECK(cheaper && cheaper->cost == 5 && cheaper->bottleneck == 3);

    // 零成本环、平行边、等价分支。改变输入顺序后仍然选中同一条路径。
    NetworkGraphConfig tie{{1, 2, 3, 4}, {{1, 1, 3, 0, 8}, {9, 1, 2, 0, 8}, {8, 1, 2, 0, 7},
                                       {4, 3, 4, 1, 8}, {5, 2, 4, 1, 8}, {6, 2, 3, 0, 8}}};
    CHECK(graph.apply_config(tie));
    const auto first = graph.shortest_path(1, 4);
    CHECK(first && first->edges == std::vector<EdgeId>({8, 5}) && first->bottleneck == 7);
    std::reverse(tie.nodes.begin(), tie.nodes.end());
    std::reverse(tie.edges.begin(), tie.edges.end());
    CHECK(graph.apply_config(tie));
    const auto reordered = graph.shortest_path(1, 4);
    CHECK(reordered && reordered->edges == first->edges);

    // 最大值本身合法，超出范围的分支不可用，其他分支仍参与比较。
    constexpr auto limit = std::numeric_limits<std::int64_t>::max();
    CHECK(graph.restore({{1, 2, 3, 4}, {{1, 1, 2, limit, limit}, {2, 2, 4, 1, 1},
                                       {3, 1, 3, limit, 1}, {4, 3, 4, 0, 1}}}));
    const auto full = graph.shortest_path(1, 2, limit);
    CHECK(full && full->bottleneck == limit);
    const auto large = graph.shortest_path(1, 4);
    CHECK(large && large->cost == limit && large->edges == std::vector<EdgeId>({3, 4}));
    CHECK(graph.set_open(4, false) && !graph.shortest_path(1, 4));
    CHECK(graph.restore({}) && graph.weak_components().empty());
}
