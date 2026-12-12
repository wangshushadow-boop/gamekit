# Objective 目标进度

仅依赖 C++20 标准库。累计目标统计总次数，发现目标只统计不同条目。两者可单独用于成就、图鉴或任务条件，宿主自行决定如何组合和发奖。

## 使用

```cpp
#include "gamekit/objective/objective.hpp"

bool explore() {
    using namespace gamekit::objective;
    Counter visits(3);
    Discovery places(0b101);
    visits.add(2);
    places.discover(1);
    places.discover(1); // 再访同一地点，进度仍为 1/2。
    visits.add();
    return places.discover(4) == Update::completed && visits.complete();
}
```

`Discovery` 用一个非零的 64 位掩码指定全部必需条目。每次传入一个对应标记。`current()` 和 `target()` 分别返回当前数量与目标数量。通过 `capture()` 取值快照，交给相同定义的实例调用 `restore()` 恢复。见[示例](demo/main.cpp)与[设计及测试边界](docs/design.md)。

## 独立接入

将本目录复制到宿主工程后，用 `add_subdirectory` 引入并链接 `gamekit::objective`。也可从仓库根目录独立验证。

```sh
cmake -S modules/objective -B build/isolated/objective -DCMAKE_BUILD_TYPE=Release
cmake --build build/isolated/objective --config Release
ctest --test-dir build/isolated/objective -C Release --output-on-failure
build/isolated/objective/objective_benchmark
```

多配置生成器的程序位于 `Release/` 子目录。基准为一万组实例各模拟一百次访问，每次同时更新累计目标和十六种地点的发现目标，校验完成次数与重复发现次数并输出总耗时。
