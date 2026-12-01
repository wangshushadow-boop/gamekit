# Three.js 通用适配层

此目录仅提供六个通用 WASM target、CharacterClient、InventoryClient、EquipmentClient 和 CombatClient。AI/Economy 当前直接使用 WASM C ABI，按实际需求增加 JS 封装。不得放入具体游戏玩法、示例 UI 或浏览器 smoke。

根 CMake 在 Emscripten 模式装配该目录；yaml-cpp 由 cmake/WebDependencies.cmake 使用本地源码提供。通过 `GAMEKIT_BUILD_GAMES=OFF` 与 `GAMEKIT_BUILD_EXAMPLES=OFF` 可仅构建通用 WASM。完整 Web 站点通过 `./scripts/build.sh web` 构建，依赖准备遵循 [离线依赖文档](../../docs/local-dependencies.md)。

模块示例见 [examples](../../examples/README.md)，游戏专用适配见 [games/nautilus](../../games/nautilus/README.md)。通用适配不依赖这两个目录。发布产物保持 build/web/site 下的原名称。
