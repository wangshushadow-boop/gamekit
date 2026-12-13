# Placement 占地校验

给出一处候选位置和周围障碍，检查占地是否重叠、净距是否足够。支持圆和可旋转矩形。宿主提供地形结论和附近的障碍，决定是否提交摆放。模块无状态，仅依赖 C++20 标准库。

## 平面摆放

```cpp
#include "gamekit/placement/placement.hpp"
#include <array>
#include <numbers>

bool preview(bool terrain_allowed) {
    using namespace gamekit::placement;
    const Footprint candidate{{0, 0}, Rectangle{1.5, .5, std::numbers::pi / 2}};
    const std::array obstacles{Obstacle{{{2, 0}, Circle{.5}}, .25}};
    const auto result = check_placement(candidate, obstacles, terrain_allowed);
    if (!result) {
        // result.error 给出失败原因。与障碍有关时，obstacle_index 指向首个阻挡项。
        return false;
    }
    return true;
}
```

矩形参数依次是半宽、半高和逆时针旋转弧度。示例中的矩形宽 3、高 1，旋转 90 度后到圆的净距为 1，满足最小净距 0.25。见[可运行示例](demo/main.cpp)。

## 宿主已知圆心距

若地图采用球面距离或已有距离查询，可直接调用 `check_circles({1}, {.5}, 1.75, .25)`。前两项是圆半径，后两项为圆心距和最小净距。此处恰好达标，返回 `Error::none`。宿主可在遍历空间查询结果时逐项调用，无需另建平面障碍列表。

[接口](include/gamekit/placement/placement.hpp) · [输入约束、错误与算法](docs/design.md)

## 构建与验证

将目录复制到宿主项目，使用 `add_subdirectory` 并链接 `gamekit::placement`。在仓库根目录也可独立运行。

```sh
cmake -S modules/industry/placement -B build/placement -DCMAKE_BUILD_TYPE=Release
cmake --build build/placement --config Release
ctest --test-dir build/placement -C Release --output-on-failure
build/placement/placement_benchmark
```

多配置生成器的基准程序位于 `build/placement/Release/`。基准分别执行十万次圆心距检查和十万次平面检查，每个平面候选依次检测一个圆和两个矩形。两组各有五万次通过，程序核对数量后输出两组总耗时（毫秒）。运行记录应包含编译器、构建类型与机器环境。
