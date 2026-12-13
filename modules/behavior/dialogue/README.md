# Dialogue 对话分支

`DialogueGraph` 只依赖 C++20 标准库。宿主传入当前节点和满足的条件编号，查询可见选项，提交选择时得到目标节点。会话进度、台词和任务后果由宿主管理。

```cpp
#include "gamekit/dialogue/dialogue.hpp"

bool talk() {
    using namespace gamekit::dialogue;
    const DialogueGraph graph({{1, {{10, 2, 7}}}, {2, {}}});
    if (graph.options(1).status != Status::blocked) return false;
    const ConditionId active[]{7};
    const auto next = graph.choose(1, 10, active);
    return next == 2 && graph.options(*next).status == Status::ended;
}
```

节点 1 的选项 10 需要条件 7，满足后可进入终点 2。无效选择返回空值，宿主保留当前位置。详见[示例](demo/main.cpp)、[设计约束](docs/design.md)和[测试](tests/dialogue_test.cpp)。

## 独立构建

复制模块后通过 `add_subdirectory` 引入，链接 `gamekit::dialogue`。也可在仓库根目录运行以下命令。

```sh
cmake -S modules/behavior/dialogue -B build/isolated/dialogue -DCMAKE_BUILD_TYPE=Release
cmake --build build/isolated/dialogue --config Release
ctest --test-dir build/isolated/dialogue -C Release --output-on-failure
build/isolated/dialogue/dialogue_demo
build/isolated/dialogue/dialogue_benchmark
```

多配置生成器的可执行文件在构建目录的 `Release/` 下。基准在两个节点之间往返，每个节点两个选项，每步激活一个条件，查询一次并选择一次。每轮 10,000 步，共 100 轮，输出单轮耗时的 P50、P95、P99，单位为毫秒。
