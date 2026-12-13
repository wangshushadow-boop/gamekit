# Quest 任务生命周期

一个 `Quest` 管理一个角色或团队的一项任务。宿主决定谁能接取、何时满足目标和如何交付奖励。仅依赖 C++20 标准库。

## 使用

```cpp
#include "gamekit/quest/quest.hpp"

bool deliver(unsigned collected) {
    gamekit::quest::Quest quest(2, 5);
    const auto attempt = quest.accept(10);
    return attempt && quest.complete(*attempt, collected >= 3, 12);
}
```

示例任务最多完成两次。首轮在刻度 12 完成后，最早可在刻度 17 再次接取。`Quest()` 默认只能完成一次，`Quest(0, 5)` 允许每次完成后等待 5 个刻度再接取，无次数限制。宿主提供同一时间域内的非递减整数刻度，无需逐帧更新。

每次接取成功后保存返回的轮次编号。用它调用 `abandon(attempt, now)` 放弃任务，或调用 `complete(attempt, conditions_met, now)` 提交本轮条件。条件可由宿主根据 Objective 等模块的公开查询组合得出。仅首次成功完成该轮时返回 `true`。宿主应将完成记录与奖励一起保存。

用 `status()` 和 `completions()` 查询当前阶段与累计完成次数，`available(now)` 判断能否接取。通过 `capture()` 和 `restore(snapshot)` 保存和恢复任务。见[示例](demo/main.cpp)与[状态及恢复约束](docs/design.md)。

## 独立接入

将本目录复制到宿主工程，通过 `add_subdirectory` 引入并链接 `gamekit::quest`。在仓库根目录可独立构建。

```sh
cmake -S modules/activities/quest -B build/isolated/quest -DCMAKE_BUILD_TYPE=Release
cmake --build build/isolated/quest --config Release
ctest --test-dir build/isolated/quest -C Release --output-on-failure
build/isolated/quest/quest_benchmark
```

多配置生成器的程序位于 `Release/` 子目录。基准对一万项任务各运行一百轮接取、完成、重复提交与冷却检查，校验总完成次数并输出总耗时。
