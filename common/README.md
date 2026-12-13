# 公共基础

`gamekit::common` 是 C++20 头文件目标。Movement 和 Spatial 共享[向量类型](include/gamekit/common/vector.h)及[数学函数](include/gamekit/common/math.hpp)，Nautilus 的 C 接口也使用向量类型。

[输入约定](input/README.md)定义跨引擎的键位规则。具体键位映射与配置持久化由各引擎负责。

[空间查询契约](../modules/motion/spatial/docs/queries.md)由 Spatial 提供。公共层不依赖具体模块、游戏和引擎。
