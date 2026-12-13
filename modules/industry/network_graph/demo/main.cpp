#include "gamekit/network_graph/network_graph.hpp"

#include <iostream>

int main() {
    using namespace gamekit::network_graph;
    NetworkGraph graph;
    if (!graph.apply_config({{1, 2, 3}, {{10, 1, 3, 1, 2, true}, {20, 1, 2, 3, 7}, {30, 2, 3, 4, 5, true}}}))
        return 1;

    // 小批次走直达线。关闭直达线后，检查原结果并重新规划。
    const auto direct = graph.shortest_path(1, 3, 2);
    if (!direct || direct->cost != 1 || !graph.set_open(10, false) || graph.is_current(*direct)) return 1;
    const auto detour = graph.shortest_path(1, 3, 2);
    if (!detour || detour->cost != 7 || detour->bottleneck != 5) return 1;
    if (!graph.set_open(10, true) || !graph.shortest_path(1, 3, 2)) return 1;
    std::cout << "direct_cost=" << direct->cost << " detour_cost=" << detour->cost
              << " detour_capacity=" << *detour->bottleneck << '\n';
}
