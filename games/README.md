# 引擎无关游戏业务

每款游戏只拥有 C++ 业务、游戏级公共接口、规则模板、资源 ID 引用、原生测试和设计文档。不包含具体引擎代码，也不重复保存模型。只依赖 Game Kit 的公开模块接口。

[Nautilus · 螺屿](nautilus/README.md) 围绕多人动作、探索和星球家园展开。[游戏设计](nautilus/docs/game-design.md)记录玩法目标与模块分工。[Godot 桌面端](../engines/godot/nautilus/)与 [Three.js 网页端](../engines/threejs/nautilus/)共用[资源库](../assets/README.md)。

根 CMake 装配原生游戏核心，具体引擎的构建位于同级 [engines/](../engines/README.md)。新增其他引擎时复用相同游戏业务与资源 ID。
