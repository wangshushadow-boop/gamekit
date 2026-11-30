# 角色模块 / Character

阶段：P1.1；状态：v0.1 设计基线已完成，待实现。当前包含详细设计、两种带中文注释的 YAML 示例和 CMake 占位目标 `gamekit::character`，没有业务实现。下一步先写公共类型和 Manager 测试，不扩大到其他模块。

依赖边界：无业务模块依赖；仅按实际需求使用 common。

## 入口

- [模块设计与验收](docs/design.md)
- [基础步兵](templates/example.yaml) / [基础弓兵](templates/archer.yaml)（设计基线示例，当前没有加载器）
- [模块 AI 开发规则](AGENTS.md)

## 目录

`include/` 公开接口，`src/` 实现，`templates/` YAML，`bindings/` C ABI/WASM，`tests/` 单元及集成测试，`benchmarks/` 性能基准，`demo/` 独立演示，`docs/` 设计文档。

开发时遵循根目录 [开发规范](../../docs/development.md) 与 [完成验收](../../docs/definition-of-done.md)。
