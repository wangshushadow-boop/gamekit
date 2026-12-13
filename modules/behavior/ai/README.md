# AI

无状态的 C++20 决策算法库。宿主收集观测、提供规则并执行意图。核心只依赖标准库，可单独使用感知、目标选择、行为评分、周期时段匹配、决策、方向或阵型算法。

| CMake 目标 | 用途 |
| --- | --- |
| `gamekit::ai` | [C++ 头文件入口](include/gamekit/ai/ai.hpp)，支持单次和批量决策 |
| `gamekit::ai_api` | [原生 C 动态库](include/gamekit/ai/ai_api.h)，可用 `GAMEKIT_AI_API=OFF` 关闭 |
| `gamekit::ai_yaml` | [模板加载](include/gamekit/ai/template_loader.hpp)，启用时需要 yaml-cpp 0.7+ |

独立接入默认关闭 YAML。设置 `GAMEKIT_AI_YAML=ON` 后可加载[示例模板](templates/example.yaml)，原生 C 动态库也会提供 [C 模板接口](include/gamekit/ai/ai_yaml_api.h)。根工程默认开启 YAML，Nautilus 和网页示例需要它。

## 使用示例

```cpp
#include "gamekit/ai/decision.hpp"

using namespace gamekit::ai;
const Rule rule{15, 90, 1, 0, 0, AI_VISIBLE, 0, AI_NEAREST};
const Candidate candidates[] = {{12, 2, 0, 0, 0, AI_VISIBLE, 0}};
const Behavior behaviors[] = {{101, 0, 0, AI_TARGET_NEAR, 5}};
Intent intent{};
if (decide(rule, {0, 1, 0, 3}, candidates, behaviors, intent) == AI_OK) {
    // 宿主解释行为 101 和目标 12，并决定是否执行。
}
```

## 跨日时段与临时指令

宿主定义刻度单位、排班与查询频率。下面每小时一刻度，行为 205 从晚上 22 点持续到次日早上 6 点，随后切换到 101。临时指令从次日凌晨 4 点覆盖到早上 7 点。

```cpp
#include "gamekit/ai/schedule.hpp"

using namespace gamekit::ai;
bool check_schedule() {
    Schedule schedule;
    if (!schedule.apply_config({24, {{22, 6, 205, 1}, {6, 12, 101, 1}}})) return false;
    const ActionOverride order{28, 31, 42};
    std::uint32_t action = 0;
    return schedule.match(25, nullptr, action) == AI_OK && action == 205 &&
           schedule.match(30, &order, action) == AI_OK && action == 42 &&
           schedule.match(31, &order, action) == AI_OK && action == 101;
}
```

同一份 `Schedule` 可供多个角色只读查询。使用模板时，把加载结果的 `value.schedule` 传给 `apply_config`。时段匹配与 `decide` 各自独立，宿主决定如何组合结果。

## 独立接入

```sh
cmake -S tests/standalone -B build/isolated/ai -DMODULE=ai
cmake --build build/isolated/ai
ctest --test-dir build/isolated/ai --output-on-failure
```

`ai_demo` 可直接运行。启用 YAML 后也可传入模板路径。`ai_benchmark` 单独测量感知、目标选择、批量决策和时段匹配。

[设计与契约](docs/design.md) · [控制台示例](demo/main.cpp) · [测试与基准](tests/)
