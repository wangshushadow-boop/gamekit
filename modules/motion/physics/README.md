# Physics / 物理世界

Physics 提供碰撞体、刚体模拟、角色移动和同一世界内的快照回滚。每个场景独占一个 `World`，由宿主提供时间步长、重力策略和运动请求。公开头文件仅依赖 C++20 标准库。

## 接入

| CMake 目标 | 用途 |
| --- | --- |
| `gamekit::physics` | 仅使用接口和值类型，宿主可以直接注入 `World` |
| `gamekit::physics_backend` | 链接所选实现，通过 `make_world` 创建世界 |

独立构建时按[接入步骤](../../../tests/standalone/README.md)选择 `-DMODULE=physics`。默认使用本地 Jolt 5.3。`GAMEKIT_PHYSICS_BACKEND=interface` 可以只使用接口，也可以将该选项设为宿主提供的后端目标名。每个程序只链接一个工厂。

## 最小用法

```cpp
#include "gamekit/physics/physics.hpp"

double advance_box() {
    using namespace gamekit::physics;
    auto world = make_world({.body_capacity = 16});
    const auto body = world->add_rigid_box({
        .pose = {{0, 2, 0}, {0, 1, 0}, {0, 0, 1}},
        .half_extent = {.25, .25, .25},
        .motion = Motion::dynamic,
        .mass_kg = 1,
        .friction = .3
    });
    world->set_velocity(body, {1, 0, 0});
    world->simulate(.02, 2);
    return world->body_state(body).position.x;
}
```

`add_character` 创建随世界推进的刚体角色。`move_character` 接收脚底位置和速度，执行一次碰撞扫掠，返回新的脚底位置、着地和碰顶状态。两种方式的状态归属见[设计契约](docs/design.md)。

[公开接口](include/gamekit/physics/world.hpp) · [示例](demo/main.cpp) · [测试与基准](tests/) · [Jolt SDK 与 Nautilus 接入](../../../docs/local-dependencies.md#nautilus-本机开发)
