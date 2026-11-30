# 装备模块 / Equipment

阶段：P3；状态：待开发。当前只有目录、设计草案、示例 YAML 与 CMake 占位目标 `gamekit::equipment`，没有业务实现。

依赖边界：Character、Inventory 的公开操作；物品实例仍由 Inventory 管理。

## 入口

- [模块设计与验收](docs/design.md)
- [示例模板](templates/example.yaml)（字段尚未冻结，当前没有加载器）
- [模块 AI 开发规则](AGENTS.md)

## 目录

`include/` 公开接口，`src/` 实现，`templates/` YAML，`bindings/` C ABI/WASM，`tests/` 单元及集成测试，`benchmarks/` 性能基准，`demo/` 独立演示，`docs/` 设计文档。

开发时遵循根目录 [开发规范](../../docs/development.md) 与 [完成验收](../../docs/definition-of-done.md)。
