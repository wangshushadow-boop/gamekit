# Terrain 局部地形

用整数高度网格记录局部地表，支持双线性采样、矩形挖填和快照恢复。仅依赖 C++20 标准库，宿主决定网格间距和高度单位。

```cpp
#include "gamekit/terrain/terrain.hpp"

bool dig_and_fill() {
    gamekit::terrain::Terrain grid;
    if (!grid.restore({3, 2, {10, 10, 10, 10, 10, 10}})) return false;
    if (!grid.adjust({0, 0, 2, 2}, -4)) return false;
    if (!grid.adjust({2, 1, 1, 1}, 2)) return false;
    return grid.sample(1.5, 0.5) == 8.5;
}
```

示例将左侧两列挖低 4 个单位，右下角填高 2 个单位，再查询过渡位置。越界查询返回空值。修改失败时保留原地形。详见[设计约束](docs/design.md)和[恢复示例](demo/main.cpp)。

## 独立接入

在宿主工程中用 `add_subdirectory` 加入模块，链接 `gamekit::terrain`。在仓库根目录独立验证可运行以下命令。

```sh
cmake -S modules/world/terrain -B build/isolated/terrain -DCMAKE_BUILD_TYPE=Release
cmake --build build/isolated/terrain --config Release
ctest --test-dir build/isolated/terrain -C Release --output-on-failure
build/isolated/terrain/terrain_demo
build/isolated/terrain/terrain_benchmark
```

多配置生成器的可执行文件位于构建目录下的 `Release/`。基准将 256 × 256 网格划分为 1,024 个 8 × 8 区域，每轮在每个区域挖低、采样并填回，计时后校验完整快照。运行 100 轮，输出单轮耗时的 p50、p95 和 p99，单位为毫秒。
