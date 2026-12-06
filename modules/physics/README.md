# Physics

C++20 物理模块，封装 Jolt Physics 5.3。每个 `World` 持有一个物理世界，提供三角网格、圆柱、盒体、胶囊角色移动和刚体步进。角色控制器接收调用方指定的脚底坐标、当地上方向、速度和步长，返回碰撞后的脚底坐标、地面及顶部接触结果。动态平台可以查询角色支撑体与接触点速度。

模块使用本地安装的 Jolt SDK。通过 `CMAKE_PREFIX_PATH` 指向 SDK，设置 `GAMEKIT_BUILD_PHYSICS=ON` 并链接 `gamekit_physics`。构建命令见 [Nautilus Jolt 验证](../../games/nautilus/docs/jolt-platform.md)。星球生成、地图物体、动作规则和网络快照由调用方维护。
