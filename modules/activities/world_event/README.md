# WorldEvent 世界事件

每个实例管理一场活动。宿主提供活动编号、各阶段开始刻度和结束刻度。模块只依赖 C++20 标准库。

```cpp
#include "gamekit/world_event/world_event.hpp"

bool storm_ends_once() {
    using namespace gamekit::world_event;
    WorldEvent storm({7, {10, 20, 30}, 40});
    const auto changes = storm.advance(45);
    const auto repeat = storm.advance(45);
    return changes && changes->size() == 4 && storm.ended() && repeat && repeat->empty();
}
```

首次推进到 45 会依次收到刻度 10 的触发、20 和 30 的阶段切换及 40 的结束。倒退返回空值。用 `capture` 保存进度，再用相同排期的实例调用 `restore` 恢复。参见[示例](demo/main.cpp)与[设计约束](docs/design.md)。

## 独立接入

复制模块目录后使用 `add_subdirectory` 并链接 `gamekit::world_event`。当前提供 C++ 接口。也可在仓库根目录单独构建。

```sh
cmake -S modules/activities/world_event -B build/isolated/world_event -DCMAKE_BUILD_TYPE=Release
cmake --build build/isolated/world_event --config Release
ctest --test-dir build/isolated/world_event -C Release --output-on-failure
build/isolated/world_event/world_event_demo
build/isolated/world_event/world_event_benchmark
```

多配置生成器的可执行文件位于构建目录下的 `Release/`。基准每轮预建 1 万场三阶段活动，计时推进至结束并重复推进到同一刻度，校验每场产生四条通知、重复推进无通知。共 100 轮，输出每轮耗时的 P50、P95 和 P99，单位为毫秒。
