# Destruction 结构损坏

宿主提供局部受损的构件编号和每个构件承受的伤害点数。`DamageTracker` 保存剩余耐久，返回本次首次失效的构件编号，供宿主安排拆除。只依赖 C++20 标准库。

```cpp
#include "gamekit/destruction/destruction.hpp"

bool damage_wall() {
    using namespace gamekit::destruction;
    DamageTracker wall;
    if (!wall.add(1, 3) || !wall.add(2, 5)) return false;
    const PartId affected[]{1, 2};
    const auto failed = wall.apply_damage(affected, 3);
    return failed == std::vector<PartId>{1} && wall.durability(2) == 2;
}
```

再次处理构件 1 时，返回的移除列表为空。若范围内有未知构件，整批拒绝，返回 `std::nullopt`。详见[示例](demo/main.cpp)和[设计约束](docs/design.md)。

## 独立接入

将模块目录复制到工程，通过 `add_subdirectory` 加入并链接 `gamekit::destruction`。也可在仓库根目录执行以下命令。

```sh
cmake -S modules/industry/destruction -B build/isolated/destruction -DCMAKE_BUILD_TYPE=Release
cmake --build build/isolated/destruction --config Release
ctest --test-dir build/isolated/destruction -C Release --output-on-failure
build/isolated/destruction/destruction_demo
build/isolated/destruction/destruction_benchmark
```

多配置生成器的可执行文件位于构建目录下的 `Release/`。基准预先登记 1 万个构件，计时处理 100 轮，每批 10 个构件，共 10 万批，检查最后一轮恰好失效 1 万个构件。输出每轮耗时的 p50、p95 和 p99（毫秒）。
