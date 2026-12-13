# Interaction 交互目标选择

宿主提供附近目标的编号、中心距、半径、方向、优先级和可用状态。模块只返回选中的编号或失败原因。仅依赖 C++20 标准库，不保存游戏状态。

## 使用

```cpp
#include "gamekit/interaction/interaction.hpp"
#include <array>

gamekit::interaction::Selection choose() {
    using namespace gamekit::interaction;
    const std::array targets{
        Candidate{.id = 2, .distance = 1, .facing_cos = .9},
        Candidate{.id = 3, .distance = 2.5, .radius = .5, .facing_cos = .6, .priority = 1}};
    const Query query{.reach = 2, .min_facing_cos = .5};
    return query.select(targets);
}
```

目标 3 的边缘恰好距玩家 2 个单位，且优先级更高，因此选中 3。相同优先级先比较净距，再比较朝向余弦，完全相同时取首个。将 `query.target` 设为非零编号可以限制为指定目标。宿主已有单个目标时，可直接用 `query.check(candidate)` 复核。宿主持有空间索引时，可通过 `query.select(rows, project)` 将每一行按需转换为 `Candidate`。

成功时 `Selection` 转为真值，`id` 可供宿主查找实体；失败时 `id` 为 0，`error` 说明原因。权限判断、库存变化和执行时机由宿主负责。详见[接口](include/gamekit/interaction/interaction.hpp)、[设计与边界](docs/design.md)和[完整示例](demo/main.cpp)。

## 独立构建

宿主可通过 `add_subdirectory` 引入模块并链接 `gamekit::interaction`。在仓库根目录可单独构建、运行测试和基准。

```sh
cmake -S modules/behavior/interaction -B build/interaction -DCMAKE_BUILD_TYPE=Release
cmake --build build/interaction --config Release
ctest --test-dir build/interaction -C Release --output-on-failure
build/interaction/interaction_benchmark
```

多配置生成器的基准位于 `build/interaction/Release/`。基准每轮从 1000 个候选中自动选择，运行 1000 轮，轮流选中编号 1 和 2，核对编号之和为 1500 后以退出码表示是否通过。输出总耗时（毫秒）。记录结果时请附机器、编译器与构建配置。
