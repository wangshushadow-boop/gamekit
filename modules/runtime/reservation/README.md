# Reservation 资源预约

每个 `ReservationPool` 管理一处资源的有限名额。宿主按模拟时钟推进到期处理，在使用资源前检查凭证，用完即可提前释放。仅依赖 C++20 标准库。

## 使用

```cpp
#include "gamekit/reservation/reservation.hpp"

bool reserve_station() {
    gamekit::reservation::ReservationPool station(42, 2); // 资源 42 有两个名额
    if (!station.advance(100)) return false;
    const auto ticket = station.acquire(7, 5); // 持有人 7 预约 5 步
    if (!ticket || !station.advance(103) || !station.valid(*ticket)) return false;
    return station.release(*ticket);
}
```

上例在第 103 步归还名额。若未提前释放，第 105 步调用 `advance(105)` 后凭证失效。宿主可用 `available()` 查询剩余名额，用 `capture()` 和 `restore(snapshot)` 保存、恢复预约。详见[设计与恢复约束](docs/design.md)和[单名额竞争示例](demo/main.cpp)。

## 独立接入

复制本目录，通过 `add_subdirectory` 引入并链接 `gamekit::reservation`。在仓库根目录可直接验证。

```sh
cmake -S modules/runtime/reservation -B build/reservation -DCMAKE_BUILD_TYPE=Release
cmake --build build/reservation --config Release
ctest --test-dir build/reservation -C Release --output-on-failure
build/reservation/reservation_benchmark
```

多配置生成器的程序位于 `build/reservation/Release/`。基准运行 100 轮，每轮预约并校验 1,000 次，偶数编号立即释放，其余预约在下一步到期。程序校验剩余名额并输出每轮耗时的 p50、p95 和 p99，单位为微秒。
