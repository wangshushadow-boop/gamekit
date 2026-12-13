# Ability 能力

每个持有者使用一个 `AbilitySet`。模块管理授予来源、激活条件、消耗清单、独立与共享冷却和逐次充能。宿主提供当前标签、资源余额和时间，负责扣费、动作和实际效果。核心只依赖 C++20 标准库。

## 使用

```cpp
#include "gamekit/ability/ability.hpp"

bool blink(gamekit::ability::AbilitySet& abilities, double& mana) {
    using namespace gamekit::ability;
    const Resource budget[]{{"mana", mana}};
    const auto plan = abilities.prepare_activate("blink", {1, budget, 42});
    if (!plan || plan.costs().size() != 1 || plan.costs()[0].resource != "mana") return false;
    const double remaining = mana - plan.costs()[0].amount;
    if (abilities.commit(plan) != Error::none) return false;
    mana = remaining;
    return true;
}
```

先调用 `grant({definition, 42})` 授予能力。`can_activate` 可用于只读预览。由宿主调用 `advance(dt)` 推进秒数，按来源调用 `revoke_by_source(42)` 撤销。完整代码见[示例](demo/main.cpp)，提交和快照约束见[设计](docs/design.md)。

## 独立接入

复制 `modules/battle/ability/` 后使用 `add_subdirectory` 接入，链接 `gamekit::ability`。读取 [YAML 模板](templates/example.yaml) 时另链接 `gamekit::ability_yaml`，包含 `gamekit/ability/template_loader.hpp` 并在启动时调用 `load_template(path)`。加载器使用本地 yaml-cpp 0.7+。

以下命令在仓库根目录执行。去掉关闭 YAML 的选项可同时验证加载器。

```sh
cmake -S examples/standalone -B build/isolated/ability -DMODULE=ability -DGAMEKIT_ABILITY_YAML=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build/isolated/ability --config Release
ctest --test-dir build/isolated/ability -C Release --output-on-failure
build/isolated/ability/ability/ability_benchmark
```

多配置生成器的可执行文件位于 `ability/Release/`。基准对一万个独立集合各推进 100 步，每步 0.125 秒，用固定资源预算尝试激活并统计提交次数和耗时。测试和基准源码均在 `tests/`。
