# Objective 目标进度

仅依赖 C++20 标准库。累计目标统计总次数，发现目标只统计不同条目。两者可单独用于成就、图鉴或任务条件，宿主自行决定如何组合和发奖。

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

## 独立接入

将本目录复制到宿主工程后，用 `add_subdirectory` 引入并链接 `gamekit::objective`。也可从仓库根目录独立验证。

```sh
cmake -S modules/activities/objective -B build/isolated/objective -DCMAKE_BUILD_TYPE=Release
cmake --build build/isolated/objective --config Release
ctest --test-dir build/isolated/objective -C Release --output-on-failure
build/isolated/objective/objective_demo
build/isolated/objective/objective_benchmark
```

多配置生成器的程序位于 `Release/` 子目录。基准运行 100 轮，每轮一万次访问，同时更新累计目标和十六种地点的发现目标。校验完成 2 万次、重复发现 84 万次，输出总耗时和单轮 P50、P95、P99 耗时，单位均为毫秒。
