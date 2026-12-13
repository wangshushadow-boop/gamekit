# Terrain 局部地形

用整数高度网格和地下净空区间记录局部地形，支持分块编辑、地表双线性采样、多层净空查询和快照恢复。仅依赖 C++20 标准库，宿主决定网格间距和高度单位。

[分块配置示例](templates/example.yaml)由宿主读取，运行时通过 `apply_config` 调整分块尺寸。

```cpp
#include "gamekit/terrain/terrain.hpp"

bool dig_tunnel() {
    using namespace gamekit::terrain;
    Terrain grid;
    if (!grid.restore({3, 2, {10, 10, 10, 10, 10, 10}, {2}})) return false;
    const Edit edits[] = {{{0, 0, 3, 2}, Cavity{2, 6}}, {{2, 1, 1, 1}, 2}};
    const auto changes = grid.apply(edits);
    if (!changes || changes->size() != 2) return false;
    const auto sample = grid.sample_layers(1.5, 0.5);
    return sample && sample->surface == 10.5 && sample->cavities == std::vector<Cavity>{{2, 6}};
}
```

示例在两个块下方挖出净高 4 的隧道，再将右下角道路填高 2 个单位。块交界处同时保留道路和隧道。任一步失败都不改变地形。仅挖填地表可直接调用 `adjust`，只查地表可使用 `sample`。分块尺寸可用 `apply_config` 调整。详见[设计约束](docs/design.md)和[恢复示例](demo/main.cpp)。

## 独立接入

在宿主工程中用 `add_subdirectory` 加入模块，链接 `gamekit::terrain`。在仓库根目录独立验证可运行以下命令。

```sh
cmake -S modules/world/terrain -B build/isolated/terrain -DCMAKE_BUILD_TYPE=Release
cmake --build build/isolated/terrain --config Release
ctest --test-dir build/isolated/terrain -C Release --output-on-failure
build/isolated/terrain/terrain_demo
build/isolated/terrain/terrain_benchmark
```

多配置生成器的可执行文件位于构建目录下的 `Release/`。两项基准均在 256 × 256 网格上运行 100 轮，输出单轮耗时的 p50、p95 和 p99，单位为毫秒。

- 第一项每轮将 1,024 个 8 × 8 区域逐一挖低、采样并填回，计时后校验完整快照。
- 第二项每轮在横跨三个块的 48 × 8 区域内批量开挖隧道并填高道路，计时不含恢复初始地形及校验块数、地表和净空。
