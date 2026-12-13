# Vehicle 载具乘坐

每个 `Vehicle` 管理一台载具的座位和驾驶员交接，仅依赖 C++20 标准库。0 号座为驾驶位，乘员编号 0 表示空位。宿主串行提交请求，在进入驾驶位时提供驾驶许可，并自行协调实体控制权。

```cpp
#include "gamekit/vehicle/vehicle.hpp"

bool switch_driver() {
    using namespace gamekit::vehicle;
    Vehicle car(2);
    if (!car.board(10, Vehicle::driver_seat, true) || !car.board(20, 1)) return false;
    return car.handover(10, 20, true) && car.driver() == 20 && car.occupant(1) == 10;
}
```

调用 `change_seat` 换到空位，调用 `leave` 下车。换座失败保留原座位。交接要求接替者已经乘车，末尾的 `true` 表示宿主允许该乘员驾驶。详见[示例](demo/main.cpp)和[设计与恢复约束](docs/design.md)。当前仅提供原生 C++ 接口，不包含载具运动、配置加载或跨语言绑定。

## 独立接入

将模块复制到工程，通过 `add_subdirectory` 加入并链接 `gamekit::vehicle`。也可从仓库根目录运行以下命令。

```sh
cmake -S modules/motion/vehicle -B build/isolated/vehicle -DCMAKE_BUILD_TYPE=Release
cmake --build build/isolated/vehicle --config Release
ctest --test-dir build/isolated/vehicle -C Release --output-on-failure
build/isolated/vehicle/vehicle_demo
build/isolated/vehicle/vehicle_benchmark
```

多配置生成器的可执行文件位于构建目录下的 `Release/`。基准预建 10,000 台四座载具，运行 100 轮。每轮每台车完成两人上车、乘客换座、驾驶交接、核对座位和两人下车，输出整轮耗时的 P50、P95、P99，单位为毫秒。
