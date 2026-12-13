# Navigation 地面寻路

Navigation 从三角形地表生成导航网格，查询最近可行走点、两点可达性和路径拐点。宿主提供几何、角色尺寸和区域通行规则，决定何时重建、重规划及移动。模块不依赖其他 Game Kit 模块。

[公开接口](include/gamekit/navigation/navigation.hpp) · [设计与限制](docs/design.md) · [L 形走廊示例](demo/main.cpp)

## 接入

只复制 `modules/motion/navigation/` 即可使用。C++20 接口目标 `gamekit::navigation` 不包含第三方头文件。应用使用工厂时链接 `gamekit::navigation_backend`，每个程序选择一个实现。

| `GAMEKIT_NAVIGATION_BACKEND` | 依赖与用途 |
| --- | --- |
| `recast`（默认） | 使用本地 [RecastNavigation 1.6](https://github.com/recastnavigation/recastnavigation/tree/v1.6.0) 的 Recast 烘焙和 Detour 查询。仅后端链接这两个库。[上游许可](https://github.com/recastnavigation/recastnavigation/blob/v1.6.0/License.txt) |
| `interface` | 宿主实现 `World` 和 `make_world`，按需链接 `gamekit::navigation_chunks` 使用分块查询，无需 RecastNavigation |
| 已定义的 CMake 目标名 | 使用该目标提供的工厂和实现，复用模块示例及验收入口 |

根工程首次配置时检测本地 SDK，缺少 SDK 且未指定后端时默认关闭本模块。已有构建目录可显式设置 `-DGAMEKIT_BUILD_NAVIGATION=ON`。模块不会下载或安装依赖。

有本地 SDK 时，在仓库根目录将下面的安装目录替换为实际路径。多配置生成器的可执行文件位于 `navigation/Release/`。

```sh
cmake -S tests/standalone -B build/isolated/navigation -DMODULE=navigation -DCMAKE_PREFIX_PATH="<安装目录>" -DCMAKE_BUILD_TYPE=Release
cmake --build build/isolated/navigation --config Release
ctest --test-dir build/isolated/navigation -C Release --output-on-failure
build/isolated/navigation/navigation/navigation_benchmark
```

如需从已有的上游源码手动准备 SDK，使用与宿主相同的工具链和构建配置。

```sh
cmake -S "<RecastNavigation 源码目录>" -B build/recast -DCMAKE_INSTALL_PREFIX="<安装目录>" -DCMAKE_BUILD_TYPE=Release -DRECASTNAVIGATION_DEMO=OFF -DRECASTNAVIGATION_TESTS=OFF -DRECASTNAVIGATION_EXAMPLES=OFF
cmake --build build/recast --config Release
cmake --install build/recast --config Release
```

## 查询流程

用 `make_world()` 创建场景，调用 `world->rebuild(geometry)` 并检查返回值是否为 `Error::none`。需要在多个场景间复用网格时，调用 `bake` 一次，再分别 `load`。

```cpp
#include <gamekit/navigation/navigation.hpp>

namespace nav = gamekit::navigation;

nav::Result<nav::Path> plan(const nav::World& world, nav::Point start, nav::Point end) {
    nav::Query query;
    query.costs[1] = 3;  // 宿主将区域 1 定义为通行代价较高的地面。
    return world.find_path(start, end, query);
}
```

同一地表只需在几何或角色尺寸改变时重新烘焙。后续查询直接调用 `find_path`。先检查结果是否成功，再读取 `value.complete` 判断是否到达投影终点。沿路径移动前用 `world.is_current(path)` 检查网格版本。

[核心用例](tests/world_test.cpp)覆盖投影、区域过滤与代价、部分路径、搜索预算、共享网格和重建失败。[替换后端用例](tests/provider.cpp)用自定义后端验证单块与分块查询。[基准](tests/navigation_benchmark.cpp)分别记录走廊烘焙时间和一万次寻路的总耗时。

## 分块地表

地表各处的上方向不同时，使用 [`ChunkWorld`](include/gamekit/navigation/chunk_world.hpp)。默认后端目标已包含分块实现。几何、接缝、起终点和返回的拐点均用世界坐标，单位米。

1. 用 `rebuild(id, frame, geometry)` 烘焙每一块。球面地表可用块中心作为原点、向外的半径方向作为 `up`、切线方向作为 `x_axis`。
2. 宿主确认接缝可通行后，调用 `connect({a, b, point, tolerance_m})`。两个块各自的地面投影都须在容差内。允许在同一对块间指定多处双向接缝。
3. 调用 `find_path({a, start}, {b, end}, query)`。成功后检查 `value.complete`，依次使用 `value.segments` 中每段的 `path.points`。接缝两侧的投影点之间由宿主负责移动。
4. 改地后重新烘焙受影响的块，或用 `remove(id)` 卸载。成功后重新确认并连接相关接缝。移动前用 `is_current(path)` 校验整条路径。

[球面用例](tests/chunk_world_test.cpp)演示相邻三块上的跨块通行、经邻块绕行、禁行区域与改地断路。
