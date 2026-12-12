# Combat / 战斗计算库

独立于游戏引擎和其他 Game Kit 模块的纯数值计算接口。支持几何/外部命中、攻击/暴击、两种护甲规则、抗性/格挡、数值效果、目标筛选和批量结算。YAML 只在规则加载阶段解析。

- [设计与契约](docs/design.md)
- [C API](include/gamekit/combat/combat_api.h)
- [C++ API](include/gamekit/combat/combat_calculator.hpp)
- [近战规则](templates/example.yaml) / [比例护甲](templates/armor_ratio.yaml)

原生使用（不需要 Character）：

```cpp
#include "gamekit/combat/combat_calculator.hpp"
using namespace gamekit::combat;
Rule rule{COMBAT_ATTACK_MINUS_DEFENSE,100,1.8f,60,1,1,0,2,COMBAT_OFFENSE_ALL,
          {COMBAT_ARMOR,COMBAT_RESISTANCE,COMBAT_BLOCK}};
AttackInput input{{COMBAT_HIT_GEOMETRY,0,1.5f,0,.5f},
                  {20,.5f},{5,0,0,.5f,.5f}};
AttackResult result{};
if (resolve_attack(rule,input,result)==COMBAT_OK && result.hit) {
    // 由游戏业务将 result.final_damage 应用到目标；此函数不修改角色。
}
```

CMake 目标 gamekit::combat（C++）、gamekit::combat_api（原生动态库）。

构建并运行 YAML 控制台 Demo 和网页 Demo：

```bash
./scripts/build.sh all
./build/dev/modules/combat/combat_demo modules/combat/templates/example.yaml
./scripts/run_web.sh
```

访问 http://localhost:8080/demo.html ，靠近红色目标，攻击并更换武器比较伤害，穿铁盔后让目标反击。当前是即时计算演示，不含完整攻击动作/AI/冷却。
