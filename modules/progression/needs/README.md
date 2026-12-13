# Needs 生存需求

按宿主提供的模拟步数推进饱食度、休息度等需求值。每项独立计算，只依赖 C++20 标准库。

```cpp
#include "gamekit/needs/needs.hpp"

bool sleep_example() {
    using namespace gamekit::needs;
    constexpr Bounds range{0, 100};
    const auto satiety = advance(35, range, -2, 8);
    const auto rest = advance(30, range, 10, 8);
    return satiety == 19 && rest == 100;
}
```

上例每步代表一小时。睡眠八小时后，饱食度减少 16 点，休息度恢复到上限。宿主提供当前值、上下限、每步净变化量和经过步数，并在成功后保存新值。非法范围、越界初值或负步数返回空。每段使用整数和固定速率，切换活动时分段调用。详见[示例](demo/main.cpp)和[设计约束](docs/design.md)。

## 独立接入

复制模块目录，通过 `add_subdirectory` 加入工程并链接 `gamekit::needs`。也可在仓库根目录运行以下命令。

```sh
cmake -S modules/progression/needs -B build/isolated/needs -DCMAKE_BUILD_TYPE=Release
cmake --build build/isolated/needs --config Release
ctest --test-dir build/isolated/needs -C Release --output-on-failure
build/isolated/needs/needs_demo
build/isolated/needs/needs_benchmark
```

多配置生成器的可执行文件位于构建目录下的 `Release/`。基准以 50 点为初值，连续 100 轮各推进 10,000 项需求，一半每步消耗 1 点，另一半恢复 1 点。校验最终值后输出每轮耗时的 P50、P95、P99，单位为毫秒。
