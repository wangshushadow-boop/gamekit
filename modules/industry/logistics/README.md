# Logistics 运力与配送

`DeliverySchedule` 按载荷分配共享运力。每个任务记录起点、终点、载荷和预计到达刻度。宿主决定什么时候确认到达，并负责库存转移。模块仅依赖 C++20 标准库。

```cpp
#include "gamekit/logistics/logistics.hpp"

bool ship() {
    gamekit::logistics::DeliverySchedule fleet(10);
    const auto id = fleet.schedule({1, 2, 6, 5});
    if (!id || fleet.available() != 4) return false;
    const auto shipment = fleet.arrive(*id, 5);
    return shipment && shipment->destination == 2 && fleet.available() == 10;
}
```

任务占用 6 单位运力，刻度 5 起可确认到达。提前或重复确认均返回空值。调用 `cancel(*id)` 可撤销仍在途的任务。见[示例](demo/main.cpp)、[状态及恢复约束](docs/design.md)和[测试](tests/logistics_test.cpp)。

## 独立接入

将模块目录复制到工程，用 `add_subdirectory` 加入并链接 `gamekit::logistics`。也可在仓库根目录执行以下命令。

```sh
cmake -S modules/industry/logistics -B build/isolated/logistics -DCMAKE_BUILD_TYPE=Release
cmake --build build/isolated/logistics --config Release
ctest --test-dir build/isolated/logistics -C Release --output-on-failure
build/isolated/logistics/logistics_demo
build/isolated/logistics/logistics_benchmark
```

多配置生成器的可执行文件位于构建目录下的 `Release/`。基准运行 100 轮，每轮安排 1,000 次配送，取消 500 次，确认另外 500 次到达并逐个重复确认一次，校验运力全部释放。输出每轮耗时的 P50、P95 和 P99，单位为毫秒。
