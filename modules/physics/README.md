# Physics

`gamekit::physics` 仅公开 C++20 世界接口和数据类型。链接 `gamekit::physics_backend` 可使用工厂 `make_world(WorldConfig)` 创建独占实例。默认实现为 Jolt 5.3，头文件和业务代码无需包含 Jolt 类型。

- [实现选择、参数及快照约束](docs/design.md)
- [独立构建、测试和基准](../../examples/standalone/README.md)
- [本地 SDK 与 Nautilus 验证](../../games/nautilus/docs/jolt-platform.md)
