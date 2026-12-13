# Character

独立管理角色的命名属性、等级成长、资源、阵营标识和来源修正。宿主分配非零 `CharacterId`，可与 Actor 共用相同的实体编号。两个模块互不依赖。位置、朝向和控制关系由宿主管理。

| CMake 目标 | 用途 | 依赖 |
| --- | --- | --- |
| `gamekit::character` | [数值核心](include/gamekit/character/character_manager.hpp) | C++20 标准库 |
| `gamekit::character_yaml` | [模板加载](include/gamekit/character/template_loader.hpp) | 数值核心、yaml-cpp 0.7+ |
| `gamekit::character_api` | [原生 C 接口](docs/c-api.md) | YAML 加载器和数值核心 |

[设计与状态归属](docs/design.md) · [步兵模板](templates/example.yaml) · [弓兵模板](templates/archer.yaml) · [示例](demo/main.cpp) · [核心用例](tests/character_test.cpp) · [基准](tests/character_benchmark.cpp)

## 独立构建

在仓库根目录运行以下命令。默认构建全部目标。只使用数值核心时加上 `-DGAMEKIT_CHARACTER_YAML=OFF`，该模式保留核心测试和基准。保留 YAML 但不需要原生动态库时用 `-DGAMEKIT_CHARACTER_API=OFF`。

```sh
cmake -S tests/standalone -B build/isolated/character -DMODULE=character
cmake --build build/isolated/character
ctest --test-dir build/isolated/character --output-on-failure
```

## 使用示例

```cpp
#include "gamekit/character/character_manager.hpp"
#include "gamekit/character/template_loader.hpp"

using namespace gamekit::character;

CharacterManager manager;
constexpr CharacterId id=42;
auto definition=load_template("modules/progression/character/templates/example.yaml");
if(definition&&manager.register_template(definition.value)==CharacterError::none&&
   manager.create(id,"infantry_basic","blue")==CharacterError::none){
    auto change=manager.apply_resource_delta(id,"health",-20);
    auto view=manager.get_snapshot(id);
}
```

宿主已用 yaml-cpp 读取组合配置时，可将单个角色的 `YAML::Node` 传给 `parse_template(node)`。两个入口使用相同的模板校验规则，均可传入 `std::string*` 获取错误信息。

批量创建时向 `create_batch(ids,definition_id,faction)` 传入编号序列。单个角色通过 `capture(id)` 保存，先注册模板再调用 `restore(snapshot,&error)` 恢复。
