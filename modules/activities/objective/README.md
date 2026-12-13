# Objective 目标进度

仅依赖 C++20 标准库。累计目标在达标时封顶，发现目标只统计不同条目。贡献账本按参与者和类型保留本轮的全部有效贡献，宿主决定如何组合、计分和发奖。

## 成就示例

每名玩家独立持有两项目标。到访三次解锁「常客」，发现湖泊和山脊解锁「探索者」。宿主只在更新返回 `Update::completed` 时登记对应成就。`complete()` 用于展示已解锁状态。

```cpp
#include "gamekit/objective/objective.hpp"
#include <initializer_list>
#include <iostream>

int main() {
    using namespace gamekit::objective;
    constexpr auto lake = 1u, ridge = 4u;
    Counter visits(3);
    Discovery places(lake | ridge);
    for (auto place : {lake, ridge, lake, ridge}) {
        if (visits.add() == Update::completed) std::cout << "常客\n";
        if (places.discover(place) == Update::completed) std::cout << "探索者\n";
    }
}
```

`Discovery` 用一个非零的 64 位掩码指定全部必需条目。每次传入一个对应标记。`current()` 和 `target()` 分别返回当前数量与目标数量。通过 `capture()` 取值快照，交给相同定义的实例调用 `restore()` 恢复。见[示例](demo/main.cpp)与[设计及测试边界](docs/design.md)。

## 阶段目标与贡献

每个活动每轮创建一个 `ContributionLedger`。下面的玩家交付 6 件材料，阶段进度停在 5，个人贡献记为 6。后续有效交付仍可累计，重试只记一次。

```cpp
#include "gamekit/objective/contribution.hpp"
#include "gamekit/objective/objective.hpp"

int main() {
    using namespace gamekit::objective;
    ContributionLedger ledger(7, 2);
    Counter stage(5);
    // 来源、轮次、参与者、贡献类型、事实编号、数量。
    const Contribution delivery{7, 2, 10, 1, 41, 6};
    if (ledger.record(delivery) == ContributionResult::recorded) stage.add(delivery.amount);
    if (ledger.record(delivery) != ContributionResult::duplicate) return 1;
    return stage.complete() && ledger.total(10, 1) == 6 ? 0 : 1;
}
```

宿主只提交已确认的事实，在终局后停止提交。换轮时新建账本，旧轮的事实和快照无法写入新轮。将账本和阶段进度一起持久化，重启后用相同来源和轮次恢复。

## 独立接入

将本目录复制到宿主工程后，用 `add_subdirectory` 引入并链接 `gamekit::objective`。也可从仓库根目录独立验证。

```sh
cmake -S modules/activities/objective -B build/isolated/objective -DCMAKE_BUILD_TYPE=Release
cmake --build build/isolated/objective --config Release
ctest --test-dir build/isolated/objective -C Release --output-on-failure
build/isolated/objective/objective_demo
build/isolated/objective/objective_benchmark
```

多配置生成器的程序位于 `Release/` 子目录。基准运行 100 轮，每轮一万次访问，同时更新累计目标和十六种地点的发现目标。校验完成 2 万次、重复发现 84 万次，输出总耗时和单轮 P50、P95、P99 耗时。另测一万名参与者各提交 10 条贡献并逐条重试一次的总耗时，校验每人的合计。耗时单位均为毫秒。
