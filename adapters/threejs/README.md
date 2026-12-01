# Three.js 最终产品层

- `common/bindings/`：通用模块 JS Client。六个独立 WASM 目标由 common/CMakeLists.txt 构建。
- `common/rendering/`：通用模型加载、尺寸归一、复制与动画。
- `nautilus/`：最终网页游戏，直接调用 games/nautilus 的游戏级 C ABI，持有渲染、UI、输入、平台存储和引擎测试。

原生游戏业务不引用本目录。模型来源由根 [assets](../../assets/README.md) 统一管理，游戏仅按 ID 引用。Web 发布仍位于 build/web/site，保留 /nautilus/ 与模块演示原 URL。

根 CMake 装配该目录；GAMEKIT_BUILD_GAMES=OFF、GAMEKIT_BUILD_EXAMPLES=OFF 可仅构建通用 WASM。完整站点使用 `./scripts/build.sh web`，依赖遵循 [离线准备](../../docs/local-dependencies.md)。模块示例见 [examples](../../examples/README.md)。
