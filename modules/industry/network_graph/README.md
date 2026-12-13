# NetworkGraph 网络图

NetworkGraph 按方向、开闭状态和容量筛选线路，返回成本最低的可行路径及其瓶颈容量。航线、电网和管线可以各建一个实例。查询不占用容量，宿主决定何时调度和扣减运力。模块仅依赖 C++20 标准库。

```cpp
#include <gamekit/network_graph/network_graph.hpp>

bool reroute() {
    using namespace gamekit::network_graph;
    NetworkGraph graph;
    NetworkGraphConfig routes{{1, 2, 3}, {
        {10, 1, 3, 1, 2, true}, // 直达，单向，成本 1，容量 2
        {20, 1, 2, 3, 7},       // 双向，成本 3，容量 7
        {30, 2, 3, 4, 5, true}  // 单向，成本 4，容量 5
    }};
    if (!graph.apply_config(routes)) return false;
    const auto direct = graph.shortest_path(1, 3, 2);
    if (!direct || direct->cost != 1) return false;
    if (!graph.set_open(10, false) || graph.is_current(*direct)) return false;
    const auto detour = graph.shortest_path(1, 3, 2);
    return detour && detour->cost == 7 && detour->bottleneck == 5;
}
```

直达线关闭后，货物经节点 2 中转，两段共需 7 点成本，每批最多 5 件。即使直达线开放，超过 2 件的货物也必须绕行。见[关闭和重开示例](demo/main.cpp)及[路径与分区规则](docs/design.md)。

宿主读取 [YAML 示例](templates/example.yaml)，校验版本和标识后，将 `nodes` 和 `edges` 映射到 `NetworkGraphConfig`。模块不解析 YAML。用 `config()` 取得副本，`validate_config` 预检，`apply_config` 整体提交。快照保存当前图及开闭状态，可用 `capture` 和 `restore` 导出和恢复。

## 独立接入

复制本目录到宿主工程，用 `add_subdirectory(network_graph)` 引入并链接 `gamekit::network_graph`。在仓库根目录运行以下命令可独立构建、测试并执行示例和基准。

```sh
python3 tests/standalone/verify.py network_graph
```

`network_graph_benchmark` 构造 64 × 64 双向方格网，包含 4,096 个节点、8,064 条边。水平容量 5，垂直容量 10，每边成本 1。以最低容量 5 查询对角两端的最短路径 100 次，计时后检查路径长度、成本、瓶颈和版本。输出单次查询耗时的 p50、p95 和 p99，单位为毫秒。
