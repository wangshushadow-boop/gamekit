# Destruction 结构损坏

宿主按批提供受损构件编号和伤害点数。`DamageTracker` 逐批扣减，返回首次失效的构件编号。未失效的构件可维修到登记时的耐久上限。只依赖 C++20 标准库。

```cpp
#include "gamekit/destruction/destruction.hpp"

bool damage_wall() {
    using namespace gamekit::destruction;
    DamageTracker wall;
    if (!wall.add(1, 3) || !wall.add(2, 5)) return false;
    const PartId affected[]{1, 2, 1};
    const DamageBatch batches[]{{affected, 2}, {affected, 1}};
    const auto failed = wall.apply_damage(batches);
    if (failed != std::vector<PartId>{1} || wall.durability(2) != 2) return false;
    return !wall.repair(1, 10) && wall.repair(2, 10) == 3 && wall.durability(2) == 5;
}
```

同一批中构件 1 出现两次，只扣一次。它在第二批失效，之后不能维修。构件 2 仅缺 3 点，因此申请维修 10 点也只恢复 3 点。若任一批含未知编号，整次调用返回 `std::nullopt`，所有构件保持原状。详见[示例](demo/main.cpp)和[设计约束](docs/design.md)。

## 独立接入

将模块目录复制到工程，通过 `add_subdirectory` 加入并链接 `gamekit::destruction`。也可在仓库根目录执行以下命令。

```sh
cmake -S modules/industry/destruction -B build/isolated/destruction -DCMAKE_BUILD_TYPE=Release
cmake --build build/isolated/destruction --config Release
ctest --test-dir build/isolated/destruction -C Release --output-on-failure
build/isolated/destruction/destruction_demo
build/isolated/destruction/destruction_benchmark
```

多配置生成器的可执行文件位于构建目录下的 `Release/`。基准登记 1 万个耐久 101 点的构件，计时处理 100 轮。每次调用对 10 个构件连续扣两批，每批扣 1 点，共 20 万批。前 99 轮每个构件每轮维修 1 点，最后一轮检查恰好失效 1 万个构件。输出每轮耗时的 p50、p95 和 p99（毫秒）。
