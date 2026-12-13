# Loot 掉落计算

仅依赖 C++20 标准库。宿主传入规则和随机样本，获得按编号汇总的清单。模块不保存状态，资格判定、库存检查和实际发放由宿主处理。

## 使用

```cpp
#include "gamekit/loot/loot.hpp"

bool example() {
    using namespace gamekit::loot;
    Table table;
    table.guaranteed = {{1, 2, 2}};                // 固定产出两件 1 号物品
    table.independent = {{{2}, .5}};              // 独立概率 50%
    table.groups = {{{{3}, 3}, {{4, 1, 3}, 1}}};   // 按 3 比 1 选一项
    const double samples[] = {.25, .75, .5};
    const auto drops = roll(table, samples);
    return drops == Drops{{1, 2}, {2, 1}, {4, 2}};
}
```

条目中的物品按编号、最小数量、最大数量填写，两端默认均为 1。上例第一个样本使 2 号命中，第二个样本落在 4 号区间起点，第三个样本确定数量为 2。调用 `roll(table, samples, rounds)` 可连续计算多轮。只有固定保底时可直接调用 `roll(table)`。

成功时可能得到空清单。规则非法、样本不足或越界、数量溢出会返回 `std::nullopt`。详见[取样顺序与失败约束](docs/design.md)和[控制台示例](demo/main.cpp)。

## 独立接入

复制本目录，通过 `add_subdirectory` 加入宿主工程并链接 `gamekit::loot`。在仓库根目录可单独验证。

```sh
cmake -S modules/items/loot -B build/loot -DCMAKE_BUILD_TYPE=Release
cmake --build build/loot --config Release
ctest --test-dir build/loot -C Release --output-on-failure
build/loot/loot_benchmark
```

多配置生成器的程序位于 `build/loot/Release/`。独立基准计算 100 批，每批一万轮，使用固定样本，逐批校验四个编号的数量并报告总耗时。
