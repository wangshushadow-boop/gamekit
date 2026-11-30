# Game Kit

面向个人开发者的、引擎无关的 C++ 游戏模块库。以逐个模块完成、独立测试、稳定接口和可重复性能测试为目标，而不是重新实现一个游戏引擎。

## 范围与当前状态

当前为 **P1.1 角色模块设计基线**，已完成 P0 初始化；包含目录、详细角色设计、中文注释 YAML 示例和 CMake 占位目标，尚无角色、战斗等业务实现。开发顺序：角色 → 背包 → 装备 → 战斗 → AI → 经济 → 美术资源系统化。

| 模块 | 职责 | 状态 |
| --- | --- | --- |
| [角色](modules/character/README.md) | 属性、状态和生命周期 | 设计已完成，待实现（第一优先级） |
| [背包](modules/inventory/README.md) | 物品及容器 | 待开发 |
| [装备](modules/equipment/README.md) | 装备槽与属性修正 | 待开发 |
| [战斗](modules/combat/README.md) | 战斗规则、模拟与事件 | 待开发 |
| [AI](modules/ai/README.md) | 感知、决策、移动意图 | 待开发 |
| [经济](modules/economy/README.md) | 货币、交易、生产消费 | 待开发 |
| [美术资源](assets/README.md) | 独立的可移植资源库 | 待开发 |

## 工程目录

```text
game-kit/
├── modules/          # 六个 C++ 逻辑模块
├── assets/           # 原始资源和资源规范
├── common/           # 按实际需求抽取公共类型
├── adapters/threejs/ # 首个引擎适配，暂为占位
├── examples/         # 多模块组合示例
├── docs/             # 架构、路线、开发规范
├── CMakeLists.txt
├── CMakePresets.json
├── AGENTS.md
└── README.md
```

## 技术基线

C++20（后续通过各目标工具链验证后考虑 C++23）、CMake 3.20+、UTF-8 YAML 游戏配置（字段须有中文注释）、GLB/glTF 美术资源。独立原生库是第一目标，C ABI / Emscripten WASM 在模块具备稳定接口后实现。暂不强制 ECS、物理引擎、线程框架、网络框架或依赖管理器。

## 快速验证构建

安装 CMake 3.20+ 和支持 C++20 的编译器，在 Linux/macOS（已安装 Make）仓库根目录运行：

```sh
cmake --preset dev
cmake --build --preset dev
ctest --preset dev
```

初始化阶段仅验证构建配置；没有业务测试时 CTest 会提示 No tests were found，不代表业务功能通过。其他平台可用 `cmake -S . -B build/dev`、`cmake --build build/dev --config Debug`、`ctest --test-dir build/dev -C Debug`。

## 文档入口

- [总体架构](docs/architecture.md)
- [逐模块开发路线](docs/roadmap.md)
- [接口、配置与测试规范](docs/development.md)
- [模块完成验收清单](docs/definition-of-done.md)
- [AI / Codex 工作规则](AGENTS.md)

不预先选择开源许可证；待仓库所有者确定后再添加 LICENSE。第三方资源需记录来源及授权。
