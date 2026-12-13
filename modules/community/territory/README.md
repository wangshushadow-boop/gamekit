# Territory 领地归属与争夺

仅依赖 C++20 标准库。用 `TerritoryManager` 管理永久归属，用独立的 `ControlManager` 管理多方争夺产生的临时控制。两者各自保存快照，即使编号相同，控制权易手或到期也不会改变产权。

## 多方争夺临时控制

```cpp
#include "gamekit/territory/control.hpp"

bool take_control() {
    using namespace gamekit::territory;
    ControlManager points;
    if (!points.advance(100) || !points.begin_contest(10, 1, {5, 20}, {2, 3, 4})) return false;
    if (points.advance_contest(10, 1, 2, 4) != ContestResult::progressed) return false;
    if (points.advance_contest(10, 1, 3, 5) != ContestResult::captured) return false;
    return points.control(10) == Control{1, 3, 120}
        && points.advance(120) && !points.control(10);
}
```

据点 10 的第 1 轮有三方参加。第 3 方先达到 5 点，从刻度 100 起控制据点 20 个刻度。宿主按已确认的顺序提交进度，下一轮使用更大的轮次编号。[配置示例](templates/control.yaml)中的 `target` 和 `duration` 对应 `ControlConfig`。

## 永久归属

```cpp
#include "gamekit/territory/territory.hpp"

bool take_outpost() {
    using namespace gamekit::territory;
    TerritoryManager world;
    if (!world.claim(10, 1) || !world.begin_contest(10, 2, 5)) return false;
    if (world.advance_contest(10, 2, 4) != ContestResult::progressed) return false;
    if (world.owner(10) != 1) return false;
    return world.advance_contest(10, 2, 1) == ContestResult::captured
        && world.owner(10) == 2;
}
```

领地 10 由控制方 1 持有，控制方 2 累积满 5 点后接管。达到目标前可调用 `cancel_contest(10, 2)` 清空进度。直接转移使用 `transfer(10, 1, 2)`，释放使用 `release(10, 1)`，两者均校验原主。详见[示例](demo/main.cpp)和[设计约束](docs/design.md)。

## 独立接入

将模块目录复制到工程，通过 `add_subdirectory` 加入并链接 `gamekit::territory`。也可以在仓库根目录直接构建。

```sh
cmake -S modules/community/territory -B build/isolated/territory -DCMAKE_BUILD_TYPE=Release
cmake --build build/isolated/territory --config Release
ctest --test-dir build/isolated/territory -C Release --output-on-failure
build/isolated/territory/territory_benchmark
```

多配置生成器的可执行文件位于构建目录下的 `Release/`。独立基准分别在 10,000 块领地和 10,000 个据点上运行 20 轮争夺。前者检查产权和持有数量，后者检查三方争夺的胜方和到期清除。
