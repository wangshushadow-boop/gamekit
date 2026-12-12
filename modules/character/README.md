# 角色模块 / Character

玩家与 NPC 共用。C++20；配置使用 YAML，字段与 C++ 同名，附中文注释。没有游戏引擎依赖。

角色独立保存。`capture(id)` 返回 `Result<Snapshot>`，用于报告无效编号。先注册模板，再调用 `restore(snapshot, &error)` 恢复尚未占用的编号。`get_snapshot(id)` 只用于查询。恢复成功返回 `true`，错误码指针可省略。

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

角色属性和资源名由模板定义。参见[独立构建](../../examples/standalone/README.md)。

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
        auto health = manager.apply_resource_delta(character.value, "health", -20);
        auto snapshot = manager.get_snapshot(character.value);
    }
}
```

CMake 链接目标：`gamekit::character`。原生跨语言动态库目标：`gamekit::character_api`。网页和其他引擎共用 [C API](docs/c-api.md)。Unity/Godot/Unreal 专属绑定尚未实现。
