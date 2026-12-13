# PerceptionMemory 感知记忆

纯头文件 C++20 模块，仅依赖标准库。每名观察者独立保存一个目标的最后线索。宿主提供已确认的观测和模拟刻度。无须接入空间查询或决策模块。

## 使用

```cpp
#include "gamekit/perception_memory/perception_memory.hpp"

struct Point { int x, y; };

bool search() {
    using gamekit::perception_memory::Memory;
    Memory<Point> scout, partner;
    if (!scout.observe(7, {3, 5}, 0) || !scout.lose(1)) return false;
    if (!partner.observe(7, {4, 8}, 3) || !scout.receive(partner, 3)) return false;
    return scout.clue().x == 4 && scout.lost_since() == 1
        && scout.forget_if_expired(5, 2., .5);
}
```

每个刻度为 0.5 秒。观察者在刻度 1 丢失目标，刻度 3 收到新线索，刻度 5 时仍按首次丢失起算的 2 秒期限遗忘。直接重新目击会解除丢失。详见[设计与错误处理](docs/design.md)和[运行示例](demo/main.cpp)。

## 独立接入

复制本目录，通过 `add_subdirectory` 加入工程，链接 `gamekit::perception_memory`。在仓库根目录可直接验证。

```sh
cmake -S modules/behavior/perception_memory -B build/isolated/perception_memory -DCMAKE_BUILD_TYPE=Release
cmake --build build/isolated/perception_memory --config Release
ctest --test-dir build/isolated/perception_memory -C Release --output-on-failure
build/isolated/perception_memory/perception_memory_demo
build/isolated/perception_memory/perception_memory_benchmark
```

多配置生成器的程序位于构建目录下的 `Release/`。基准以 10,000 名观察者执行 100 轮观测、丢失、共享和遗忘，校验线索总和并输出总耗时。
