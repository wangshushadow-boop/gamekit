# Research 科技研究

每个 `ResearchTree` 独立管理一棵科技树。宿主提供科技定义和每次投入的研究点，所有前置解锁后才能推进下一项。仅依赖 C++20 标准库。

```cpp
#include "gamekit/research/research.hpp"

bool research_engine() {
    using namespace gamekit::research;
    ResearchTree tree({{1, 3}, {2, 5, {1}}});
    if (tree.advance(1, 3) != AdvanceResult::unlocked) return false;
    if (tree.advance(2, 4) != AdvanceResult::progressed) return false;
    return tree.advance(2, 1) == AdvanceResult::unlocked;
}
```

`progress(id)` 查询点数和研究资格。只有 `advance` 返回 `unlocked` 时才触发首次解锁，重复请求返回 `rejected`。恢复快照需要相同的科技定义和顺序，详见[示例](demo/main.cpp)与[设计约束](docs/design.md)。

## 独立接入

复制本目录后用 `add_subdirectory` 加入工程并链接 `gamekit::research`。从仓库根目录可单独验证。

```sh
cmake -S modules/progression/research -B build/isolated/research -DCMAKE_BUILD_TYPE=Release
cmake --build build/isolated/research --config Release
ctest --test-dir build/isolated/research -C Release --output-on-failure
build/isolated/research/research_demo
build/isolated/research/research_benchmark
```

多配置生成器的可执行文件位于构建目录的 `Release/` 下。基准在 1,000 项链式依赖上运行 100 轮，每轮推进 2,000 次并校验 1,000 次解锁，输出单轮 P50、P95 和 P99 毫秒数。建树与恢复初始状态不计时。
