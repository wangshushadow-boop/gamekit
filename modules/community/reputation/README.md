# Reputation 声望与好感度

仅依赖 C++20 标准库。每个实例管理一个可增减的分数，支持负分、上下限和可选等级。由宿主决定关系双方和变更来源。

## 使用

```cpp
#include "gamekit/reputation/reputation.hpp"

bool example() {
    using namespace gamekit::reputation;
    const Rules rules{-100, 100, {-20, 0, 50}};
    Reputation standing(rules, -30);
    const auto change = standing.adjust(40);
    if (change.previous_level != 0 || change.level != 2) return false;
    Reputation restored(rules);
    return restored.restore(standing.capture()) && restored.score() == 10;
}
```

`Rules` 依次指定下限、上限和各级起始分数。达到阈值即计入新等级。只需计分时可使用 `Reputation friendship({0, 100});`，超过上限的分数会停在 100。详情见[设计](docs/design.md)和[控制台示例](demo/main.cpp)。

## 独立接入

将本目录复制到宿主工程，用 `add_subdirectory` 加入并链接 `gamekit::reputation`。在仓库根目录可单独验证。

```sh
cmake -S modules/community/reputation -B build/isolated/reputation -DCMAKE_BUILD_TYPE=Release
cmake --build build/isolated/reputation --config Release
ctest --test-dir build/isolated/reputation -C Release --output-on-failure
build/isolated/reputation/reputation_benchmark
```

多配置生成器的程序在 `Release/` 子目录。基准对一万个实例交替加减分数共一百轮，检查累计等级和最终分数，报告变更总耗时。
