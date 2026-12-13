# Combat

C++20 头文件计算库。宿主提供规则、接触数据、攻防数值和随机采样，Combat 返回命中、暴击、格挡、原始伤害和最终伤害。候选筛选由 Spatial 提供，生命值变更由宿主提交给 Character。三个模块可分别使用。

| CMake 目标 | 用途 |
| --- | --- |
| `gamekit::combat` | [C++ 计算接口](include/gamekit/combat/combat.hpp)，仅依赖标准库 |
| `gamekit::combat_api` | [原生 C 动态库](include/gamekit/combat/combat_api.h)，可通过 `GAMEKIT_COMBAT_API=OFF` 关闭 |
| `gamekit::combat_yaml` | [YAML 规则加载](include/gamekit/combat/template_loader.hpp)，需要 yaml-cpp 0.7+ |

独立接入时默认关闭 YAML。设置 `GAMEKIT_COMBAT_YAML=ON` 后可加载模板，启用原生 C 动态库时也会提供 [C 模板接口](include/gamekit/combat/combat_yaml_api.h)。仓库根工程默认开启 YAML，Nautilus 和网页示例需要它。

## 原生用法

```cpp
#include "gamekit/combat/combat.hpp"

using namespace gamekit::combat;
Rule rule{COMBAT_ATTACK_MINUS_DEFENSE, 100, 1.8f, 60, 1, 1, 0, 2, COMBAT_OFFENSE_ALL,
          {COMBAT_ARMOR, COMBAT_RESISTANCE, COMBAT_BLOCK}};
AttackInput input{{COMBAT_HIT_GEOMETRY, 0, 1.5f, 0, .5f},
                  {20, .5f}, {5, 0, 0, .5f, .5f}};
AttackResult result{};
if (resolve_attack(rule, input, result) == COMBAT_OK && result.hit) {
    // 宿主将 -result.final_damage 提交给目标的生命资源。
}
```

## 独立接入

```sh
cmake -S examples/standalone -B build/isolated/combat -DMODULE=combat
cmake --build build/isolated/combat
ctest --test-dir build/isolated/combat --output-on-failure
```

`combat_demo` 可直接运行。启用 YAML 后也可以传入[近战规则](templates/example.yaml)或[比例护甲规则](templates/armor_ratio.yaml)的路径。`combat_benchmark` 单独测量批量结算。

[计算契约](docs/design.md) · [示例](demo/main.cpp) · [测试与基准](tests/)
