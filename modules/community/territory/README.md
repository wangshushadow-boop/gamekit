# Territory 领地归属与争夺

仅依赖 C++20 标准库。每块领地可以直接认领、释放或转移，也可以由宿主逐步推进争夺。宿主决定参与资格、每次增加的进度以及何时中断。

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

多配置生成器的可执行文件位于构建目录下的 `Release/`。独立基准预先认领 10,000 块领地，再计时运行 20 轮争夺，每轮验证归属和持有数量。
