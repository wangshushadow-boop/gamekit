# AI模块 / Ai

阶段：P5；状态：待开发。当前只有目录、设计草案、示例 YAML 与 CMake 占位目标 `gamekit::ai`，没有业务实现。

依赖边界：通过 Character 只读状态及 Combat/移动指令接口协作，不直接修改权威状态。

## 入口

- [模块设计与验收](docs/design.md)
- [示例模板](templates/example.yaml)（字段尚未冻结，当前没有加载器）
- [模块 AI 开发规则](AGENTS.md)

## 目录

`include/` 公开接口，`src/` 实现，`templates/` YAML，`bindings/` C ABI/WASM，`tests/` 单元及集成测试，`benchmarks/` 性能基准，`demo/` 独立演示，`docs/` 设计文档。

开发时遵循根目录 [开发规范](../../docs/development.md) 与 [完成验收](../../docs/definition-of-done.md)。
