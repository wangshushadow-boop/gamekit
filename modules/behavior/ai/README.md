# AI

无状态的 C++20 决策算法库。宿主收集观测、提供规则并执行意图。核心只依赖标准库，可单独使用感知、目标选择、行为评分、决策、方向或阵型算法。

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

## 独立接入

```sh
cmake -S examples/standalone -B build/isolated/ai -DMODULE=ai
cmake --build build/isolated/ai
ctest --test-dir build/isolated/ai --output-on-failure
```

`ai_demo` 可直接运行。启用 YAML 后也可传入模板路径。`ai_benchmark` 单独测量感知、目标选择和批量决策。

[设计与契约](docs/design.md) · [控制台示例](demo/main.cpp) · [测试与基准](tests/)
