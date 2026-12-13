# Construction 构件拼接

管理地基、插槽吸附和构件支撑，只依赖 C++20 标准库。宿主指定目标插槽、接头类型和容差，先预览吸附位置，再通过 Placement 检查占地。连接时重新检查插槽，失败保留原有结构。

```cpp
#include "gamekit/construction/construction.hpp"

bool build_wall() {
    using namespace gamekit::construction;
    Structure house;
    if (!house.add_foundation(1, {}, {{7, {0, 1, 0}}})) return false;
    const Connection wall{1, 0, 7};
    const Position proposed{0.1, 1, 0};
    const auto joint = house.snap(wall, proposed, 0.2);
    if (!joint) return false;
    return house.connect(2, wall, proposed, 0.2) && house.support(2) == wall;
}
```

示例假定占地已许可。墙体接头离地基的第一个插槽 0.1 米，在 0.2 米容差内，最终吸附到 `(0, 1, 0)`。每个构件只有一个直接支撑，须从末端开始拆除。参见[设计](docs/design.md)与[搭建和拆除示例](demo/main.cpp)。

## 独立运行

可用 `add_subdirectory` 引入并链接 `gamekit::construction`，或在仓库根目录运行以下命令。

```sh
cmake -S modules/industry/construction -B build/isolated/construction -DCMAKE_BUILD_TYPE=Release
cmake --build build/isolated/construction --config Release
ctest --test-dir build/isolated/construction -C Release --output-on-failure
build/isolated/construction/construction_demo
build/isolated/construction/construction_benchmark
```

多配置生成器的可执行文件位于构建目录下的 `Release/`。基准预先创建 10,000 个地基，每轮连接 10,000 个构件、核对支撑再全部拆除，输出 100 轮总耗时样本的 p50、p95、p99，单位为毫秒。
