# Environment 环境暴露

给定一项环境读数的安全范围和一组恒定读数的时间段，`calculate_exposure` 分别返回低于下限和高于上限的累计暴露量。只依赖 C++20 标准库。

```cpp
#include "gamekit/environment/environment.hpp"

bool check_temperature() {
    using namespace gamekit::environment;
    constexpr Interval temperatures[]{{-5, 2}, {20, 4}, {34, 0.5}};
    const auto result = calculate_exposure({0, 30}, temperatures);
    return result && result->below == 10 && result->above == 2;
}
```

安全范围为 0 至 30 °C。低温段持续 2 秒，累计 10 °C·秒。室温段无影响。高温段持续半秒，累计 2 °C·秒。输入无效或计算溢出时返回 `std::nullopt`。宿主根据结果决定如何影响角色或居民。详见[示例](demo/main.cpp)和[设计约束](docs/design.md)。

## 独立接入

将模块目录复制到工程，通过 `add_subdirectory` 加入并链接 `gamekit::environment`。也可从仓库根目录运行以下命令。

```sh
cmake -S modules/world/environment -B build/isolated/environment -DCMAKE_BUILD_TYPE=Release
cmake --build build/isolated/environment --config Release
ctest --test-dir build/isolated/environment -C Release --output-on-failure
build/isolated/environment/environment_demo
build/isolated/environment/environment_benchmark
```

多配置生成器的可执行文件位于构建目录下的 `Release/`。基准每轮计算 10,000 段，循环输入低温、室温、高温和零时长段。每轮校验两侧总量，输出 100 轮单批耗时的 P50、P95、P99，单位为毫秒。
