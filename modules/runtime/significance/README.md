# Significance 重要性分级

根据最近观察者距离和上一轮分级，建议对象采用完整、降低或最低更新频率。仅依赖 C++20 标准库。宿主提供同一单位的距离，决定何时强制提升，并负责实际调度。

## 使用

```cpp
#include "gamekit/significance/significance.hpp"

void example() {
    using namespace gamekit::significance;
    const DistanceBands bands(10, 30, 2);
    const UpdateRates rates{60, 20, 5};
    Level previous = Level::full;
    ObserverDistances observers;
    observers.observe(45);
    observers.observe(11);
    previous = bands.classify(observers.nearest(), previous);
    const auto hz = rates.recommended_hz(previous); // 仍在 12 米的退出界内，建议 60 Hz。
    (void)hz;
}
```

每轮为每个对象重新创建或清空 `ObserverDistances`，保留上轮的 `Level`。已有空间索引时，从每位观察者查找 `bands.query_radius()` 以内的对象即可。强制完整更新可传 `classify(distance, previous, true)`。不同通道可共用分级，各自用一份 `UpdateRates` 查询频率。

见[完整示例](demo/main.cpp)、[接口](include/gamekit/significance/significance.hpp)和[边界与迟滞规则](docs/design.md)。

## 独立构建

复制整个目录到宿主工程，调用 `add_subdirectory(significance)`，链接 `gamekit::significance`。也可以从仓库根目录运行以下命令。

```sh
cmake -S modules/runtime/significance -B build/isolated/significance -DCMAKE_BUILD_TYPE=Release
cmake --build build/isolated/significance --config Release
ctest --test-dir build/isolated/significance -C Release --output-on-failure
build/isolated/significance/significance_demo
build/isolated/significance/significance_benchmark
```

多配置生成器将可执行文件放在构建目录的 `Release/` 下。[基准](tests/significance_benchmark.cpp)对 10,000 个对象各合并 4 位观察者的距离，按上轮结果重新分级，强制提升其中 1%，并查询更新频率。输出 100 轮整批耗时的 p50、p95、p99，单位为微秒。计时不含空间查询、距离生成和实际调度。
