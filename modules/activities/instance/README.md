# Instance 副本挑战

一个 `Challenge` 记录一个副本当前代次的准入队伍和关卡进度。首支获准的队伍独占本次挑战，同队重入保留进度。重置后可接纳其他队伍，旧代次的命令一律失效。仅依赖 C++20 标准库。

```cpp
#include "gamekit/instance/instance.hpp"

bool clear_challenge() {
    using namespace gamekit::instance;
    Challenge challenge(10, 2);
    const auto run = challenge.run();
    if (!challenge.admit(run, 7, true)) return false;
    if (challenge.advance(run, 7, 1) != AdvanceResult::progressed) return false;
    return challenge.advance(run, 7, 2) == AdvanceResult::completed;
}
```

示例中副本 10 有两关，宿主已核实队伍 7 具备准入资格。异步请求应保存发起时的 `run`。宿主决定何时调用 `reset(run)`，负责场景与奖励。用 `capture` 保存快照，在同编号、同关卡数的对象上调用 `restore`。运行中拒绝回退代次或同代进度。详见[独立示例](demo/main.cpp)和[设计约束](docs/design.md)。

## 独立接入

复制本目录，通过 `add_subdirectory` 引入并链接 `gamekit::instance`。在仓库根目录也可直接运行以下命令。

```sh
cmake -S modules/activities/instance -B build/isolated/instance -DCMAKE_BUILD_TYPE=Release
cmake --build build/isolated/instance --config Release
ctest --test-dir build/isolated/instance -C Release --output-on-failure
build/isolated/instance/instance_demo
build/isolated/instance/instance_benchmark
```

多配置生成器的可执行文件位于构建目录下的 `Release/`。基准预建 1,000 个副本，运行 100 轮。每轮每个副本准入一队、依次通过两关并重置，输出单轮耗时的 P50、P95、P99，单位为毫秒。
