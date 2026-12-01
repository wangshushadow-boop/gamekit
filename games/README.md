# 引擎无关游戏业务

每款游戏只拥有 C++ 业务、游戏级公共接口、规则模板、资源 ID 引用、原生测试和设计文档。不包含具体引擎代码，也不重复保存模型。只依赖 Game Kit 的公开模块接口。

[Nautilus · 螺屿](nautilus/README.md) 是星球家园游戏，最终网页产品在 [adapters/threejs/nautilus](../adapters/threejs/nautilus/)。共享资源在 [assets](../assets/README.md)。

根 CMake 装配原生游戏核心，具体引擎构建归对应 adapters。新增其他引擎时复用相同游戏业务与资源 ID。
