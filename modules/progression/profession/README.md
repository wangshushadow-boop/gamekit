# Profession 职业与熟练度

每个 `ProfessionSet` 记录一名持有者学过的职业与各自的熟练度。宿主定义职业编号和各等级需要的累计点数。只依赖 C++20 标准库。

## 使用

```cpp
#include "gamekit/profession/profession.hpp"

bool example() {
    using namespace gamekit::profession;
    ProfessionSet player({{1, {10, 30}}, {2, {5, 15}}});
    if (!player.learn(1) || !player.learn(2)) return false;
    if (!player.practice(1, 5) || !player.practice(2, 5)) return false;
    return player.progress(1) == Progress{5, 0} && player.progress(2) == Progress{5, 1};
}
```

达到阈值即升级，最后一个阈值也是熟练度上限。练习失败时进度保持不变。用 `capture()` 取得整组快照，再用相同的职业定义构造实例并调用 `restore(snapshot)`。详见[设计与限制](docs/design.md)、[控制台示例](demo/main.cpp)和[核心测试](tests/profession_test.cpp)。

## 独立接入

将本目录复制到宿主工程，使用 `add_subdirectory` 加入并链接 `gamekit::profession`。在仓库根目录执行以下命令可单独验证。

```sh
cmake -S modules/progression/profession -B build/isolated/profession -DCMAKE_BUILD_TYPE=Release
cmake --build build/isolated/profession --config Release
ctest --test-dir build/isolated/profession -C Release --output-on-failure --no-tests=error
build/isolated/profession/profession_demo
build/isolated/profession/profession_benchmark
```

多配置生成器的程序在 `Release/` 子目录。基准预先为 1,000 名持有者各学习 10 个职业，连续运行 100 轮。每轮每个职业增加 1 点并查询一次进度，核对等级总和，报告单轮 P50、P95 和 P99 耗时（毫秒）。
