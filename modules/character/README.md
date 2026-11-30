# 角色模块 / Character

v0.1 最小实现，玩家与 NPC 共用。C++20；配置使用 YAML，字段与 C++ 同名，附中文注释。没有游戏引擎依赖。

- [设计与接口](docs/design.md)
- [测试记录](docs/verification.md)
- [步兵模板](templates/example.yaml) / [弓兵模板](templates/archer.yaml)

## 构建与运行

Ubuntu/Debian 安装依赖（yaml-cpp 0.7+，MIT 许可证；其他平台安装对应开发包）：

```bash
sudo apt install g++ cmake libyaml-cpp-dev
```

从仓库根目录运行：

```bash
cmake --preset dev
cmake --build --preset dev
ctest --preset dev
./build/dev/modules/character/character_demo modules/character/templates
cmake --preset release
cmake --build --preset release
./build/release/modules/character/character_benchmark
```

原生核心测试、ASan/UBSan 和基准已通过；Linux CI 的 4 项 CTest、WASM 和 Three.js 浏览器测试均通过。详见 [验证记录](docs/verification.md)。

## 使用示例

```cpp
#include "gamekit/character/character_manager.hpp"
#include "gamekit/character/template_loader.hpp"

using namespace gamekit::character;

CharacterManager manager;
auto definition = load_template("modules/character/templates/example.yaml");
if (definition && manager.register_template(definition.value) == CharacterError::none) {
    auto character = manager.create("infantry_basic", "blue");
    if (character) {
        auto health = manager.apply_health_delta(character.value, -20);
        auto snapshot = manager.get_snapshot(character.value);
    }
}
```

CMake 链接目标：`gamekit::character`。原生跨语言动态库目标：`gamekit::character_api`。网页和其他引擎共用 [C API](docs/c-api.md)。Unity/Godot/Unreal 专属绑定尚未实现。
