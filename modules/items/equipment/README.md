# Equipment 装备

Equipment 按宿主提供的槽位布局管理装配规则、实例占用和属性修正描述。核心只依赖 C++20 标准库。物品归属由 Inventory 管理，属性计算由 Character 完成，跨模块换装见[组合层](../../../modules/integration/README.md)。

| CMake 目标 | 用途 |
| --- | --- |
| `gamekit::equipment` | [C++ 入口](include/gamekit/equipment/equipment.hpp)，支持任意非空槽位布局 |
| `gamekit::equipment_yaml` | [模板加载器](include/gamekit/equipment/template_loader.hpp)，开启 `GAMEKIT_EQUIPMENT_YAML` 后需要 yaml-cpp 0.7+ |
| `gamekit::equipment_api` | [独立 C 接口](include/gamekit/equipment/equipment_api.h)，可用 `GAMEKIT_EQUIPMENT_API=OFF` 关闭 |

独立接入默认关闭 YAML，根工程为 Nautilus 和组合示例开启 YAML。C 调用方可通过 `gear_configure` 和 `gear_register_template` 直接配置，也可在启用 YAML 后使用 [C 模板接口](include/gamekit/equipment/equipment_yaml_api.h)。

## 使用示例

```cpp
#include "gamekit/equipment/equipment.hpp"

bool install_panel() {
    using namespace gamekit::equipment;
    using E = EquipmentError;
    EquipmentManager manager;
    if (manager.configure({{"roof", {"solar"}}}) != E::none) return false;
    EquipmentDefinition panel{1, "panel.basic", "panel", "roof", {{"power", ModifierOperation::add, 3}}};
    if (manager.register_template(panel, "solar") != E::none || manager.attach(10) != E::none) return false;
    return manager.change(10, 0, Operation::equip, {42, "panel"}) == E::none;
}
```

`get_loadout` 返回短期只读视图。`capture` 保存布局顺序和穿戴关系。恢复时先在空管理器配置相同布局并注册模板，再调用 `restore(state, &error)`。

## 独立接入

```sh
cmake -S tests/standalone -B build/isolated/equipment -DMODULE=equipment
cmake --build build/isolated/equipment
ctest --test-dir build/isolated/equipment --output-on-failure
```

`equipment_demo` 可直接运行。启用 YAML 时可传入[槽位布局](templates/slots.yaml)和[示例装备](templates/example.yaml)的文件路径。`equipment_benchmark` 单独运行。

[设计与契约](docs/design.md) · [控制台示例](demo/main.cpp) · [测试与基准](tests/)
