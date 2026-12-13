# Construction 构件拼接

管理地基、多支点吸附与拆除影响，只依赖 C++20 标准库。宿主提供候选插槽并检查占地。多个接头能同时对齐时，`snap` 返回构件原点，`connect` 重新校验后一次占用全部插槽。

```cpp
#include "gamekit/construction/construction.hpp"

bool build_beam() {
    using namespace gamekit::construction;
    Structure house;
    if (!house.apply_config({0.15})) return false;
    if (!house.add_foundation(1, {}, {{7, {0, 1, 0}}}) ||
        !house.add_foundation(2, {4, 0, 0}, {{7, {0, 1, 0}}})) return false;
    const std::vector<Connection> ends{{1, 0, 7, {-2, 0, 0}}, {2, 0, 7, {2, 0, 0}}};
    const Position proposed{2.1, 1, 0};
    if (!house.snap(ends, proposed) || !house.connect(3, ends, proposed)) return false;
    const auto plan = house.preview_removal({1});
    return plan && plan->unsupported.empty() && house.remove(*plan) && house.supports(3).size() == 1;
}
```

示例假定占地已许可。梁的两个接头分别距中心两米，吸附后梁中心位于 `(2, 1, 0)`。拆除左侧地基，梁由右侧地基继续支撑。宿主可将多个失效构件一起交给 `preview_removal`，根据连带失撑清单决定是否提交。参见[设计](docs/design.md)、[配置](templates/example.yaml)和[完整示例](demo/main.cpp)。

## 独立运行

可用 `add_subdirectory` 引入并链接 `gamekit::construction`，或在仓库根目录运行以下命令。

```sh
python3 -B tests/standalone/verify.py construction
```

基准每轮准备 10,000 根双支点梁，计时批量预览、复核及拆除每根梁一侧的地基，核对全部梁保留。建造和清理不计时。输出 100 轮样本的 p50、p95、p99，单位为毫秒。
