# Energy 供电与储能

仅依赖 C++20 标准库。宿主提供单步发电量、储能和按优先顺序排列的负载需求。`allocate` 先分配发电量，再用储能补缺，余电充满后计入弃电。所有数值采用同一整数能量单位。输入为负或储能超过容量时返回 `std::nullopt`。

```cpp
#include "gamekit/energy/energy.hpp"

bool power_factory() {
    using namespace gamekit::energy;
    constexpr Amount demands[] = {6, 4};
    const auto result = allocate(5, {3, 3}, demands);
    return result && result->supplied[0] == 6 && result->supplied[1] == 2
        && result->stored == 0;
}
```

第一项负载优先获得 6，第二项得到剩余的 2。宿主将 `result->stored` 作为下一步的初始储能。详见[昼夜示例](demo/main.cpp)和[设计约束](docs/design.md)。

## 独立接入

复制模块后使用 `add_subdirectory` 并链接 `gamekit::energy`。在仓库根目录可直接验证。

```sh
cmake -S modules/industry/energy -B build/isolated/energy -DCMAKE_BUILD_TYPE=Release
cmake --build build/isolated/energy --config Release
ctest --test-dir build/isolated/energy -C Release --output-on-failure
build/isolated/energy/energy_demo
build/isolated/energy/energy_benchmark
```

多配置生成器的可执行文件位于构建目录下的 `Release/`。基准对 10,000 个负载交替执行供电过剩和不足两种结算，共 1,000 步。输出每步耗时的 p50、p95 和 p99（毫秒），包含供电总量、期末储能和弃电校验。
