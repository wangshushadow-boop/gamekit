# Interest 观察者订阅

仅依赖 C++20 标准库。每个观察者按距离和优先关系决定保留哪些对象，在行数预算内选出本轮更新，并返回入场与离场增量。宿主提供完整候选、距离和模拟刻度，决定何时提交更新。

## 使用

```cpp
#include "gamekit/interest/interest.hpp"

bool observe() {
    using namespace gamekit::interest;
    constexpr Rules rules{10, 20, 30, 35, 1, 2, 4, 2};
    SubscriptionSet view;
    Candidate rows[]{{1, 0}, {2, 30}, {3, 60, true}};
    const auto first = view.select(rules, 1, 1, rows);
    rows[2].priority = false;
    const auto second = view.select(rules, 1, 2, rows);
    return first.entered.size() == 2 && second.left.front() == 3 &&
           second.entered.front() == 2 && view.members().contains(2);
}
```

规则依次为近、中、进入、离开距离，近、中、远更新周期和每轮行数上限。上例中观察者 1 和优先对象 3 占满第一轮预算。下一轮对象 3 失去优先标记并离开，等待中的对象 2 首次收到更新。此后它可以在距离 30 到 35 之间保持订阅。

`members()` 提供当前成员的只读视图。`reset()` 清空成员和等待记录，下一轮重新建立基线。多通道场景可调用 `select_updates` 对独立的到期列表排序并截取预算内的行。见[示例](demo/main.cpp)和[状态与边界约束](docs/design.md)。

## 独立接入

将 `modules/runtime/interest/` 复制到宿主工程，通过 `add_subdirectory` 加入并链接 `gamekit::interest`。在仓库根目录可直接验证。

```sh
cmake -S modules/runtime/interest -B build/isolated/interest -DCMAKE_BUILD_TYPE=Release
cmake --build build/isolated/interest --config Release
ctest --test-dir build/isolated/interest -C Release --output-on-failure
build/isolated/interest/interest_benchmark
```

多配置生成器的程序位于 `Release/` 子目录。基准对 128、512、2048 个候选分别执行 100 轮，每轮最多选出 64 行，校验预算、观察者优先和完整入场，输出更新总数与总耗时。
