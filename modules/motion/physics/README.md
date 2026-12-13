# Physics / 物理世界

Physics 提供碰撞体、刚体模拟、角色移动和同一世界内的快照回滚。每个场景独占一个 `World`，由宿主提供时间步长、重力策略和运动请求。公开头文件仅依赖 C++20 标准库。

## 接入

| CMake 目标 | 用途 |
| --- | --- |
| `gamekit::physics` | 使用接口、值类型和重力场采样，宿主可以直接注入 `World` |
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

## 独立采样重力

只需链接 `gamekit::physics`。以下示例在同一参考系中采样一个匀速移动的球心场和一个固定失重区。

```cpp
#include "gamekit/physics/gravity.hpp"

gamekit::physics::Vector acceleration_at(gamekit::physics::Vector position, double elapsed_s) {
    using namespace gamekit::physics;
    const GravityField fields[] = {
        {.effect = RadialGravity{9.8, 100}, .velocity = {1, 0, 0}},
        {.effect = ZeroGravity{}, .center = {0, 120, 0}, .radius_m = 10, .transition_m = 2}
    };
    return sample_gravity(position, fields, elapsed_s);
}
```

返回值单位为米/秒²。每步对同一物体只用合加速度更新一次速度，再提交给扫掠或模拟。恒定场可用 `UniformGravity{{0, -9.8, 0}}`。详见[区域过渡与叠加规则](docs/design.md#重力场采样)和[调参示例](templates/example.yaml)。

[公开接口](include/gamekit/physics/world.hpp) · [示例](demo/main.cpp) · [测试与基准](tests/) · [本地依赖准备](../../../scripts/local-dependencies.md)
