# Jolt 双人移动平台原型

Linux 独立服务器提供可选的 `--jolt-platform` 场景，监听本机回环地址。两个客户端各控制一个席位，服务器每 20 毫秒推进一次 Jolt，每步分两个物理子步，每三步发送同一世界快照。两人均在线时场景推进。

平台从星球赤道的 +X 方向出发，以 2 米/秒沿赤道运动并旋转。星球半径、重力和起跳速度读取 Nautilus 的 `world.yaml`。两个 Jolt Character 和 12 千克的箱子分别按所在位置受到指向星心的加速度。站立和行走使用平台接触点速度，起跳后按自身速度飞行。箱子的移动由胶囊与箱子的接触产生。

## 本地依赖和构建

以下命令供 Linux 或 WSL 手动执行，使用项目已有的 C++ 工具链、yaml-cpp 和 Python 3。SDK 使用 Jolt Physics v5.3.0（MIT），提交 `0373ec0dd762e4bc2f6acdb08371ee84fa23c6db`。如已有该版本的安装目录，直接设置 `CMAKE_PREFIX_PATH`。

```bash
git clone --depth 1 --branch v5.3.0 https://github.com/jrouwe/JoltPhysics.git build/deps/jolt-5.3
cmake -S build/deps/jolt-5.3/Build -B build/jolt-sdk-build \
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_POSITION_INDEPENDENT_CODE=ON -DINTERPROCEDURAL_OPTIMIZATION=OFF \
  -DOVERRIDE_CXX_FLAGS=OFF -DGENERATE_DEBUG_SYMBOLS=OFF \
  -DTARGET_HELLO_WORLD=OFF -DTARGET_UNIT_TESTS=OFF -DTARGET_PERFORMANCE_TEST=OFF \
  -DTARGET_SAMPLES=OFF -DTARGET_VIEWER=OFF \
  -DCMAKE_INSTALL_PREFIX="$PWD/build/deps/jolt-install"
cmake --build build/jolt-sdk-build --target Jolt -j8
cmake --install build/jolt-sdk-build
cmake -S . -B build/jolt-server -DCMAKE_BUILD_TYPE=Release \
  -DGAMEKIT_BUILD_PHYSICS=ON -DCMAKE_PREFIX_PATH="$PWD/build/deps/jolt-install"
cmake --build build/jolt-server --target nautilus_server -j8
ctest --test-dir build/jolt-server -R nautilus.jolt_platform -V
```

## 双席位验证

CTest 启动服务端与两个 TCP 客户端。主人走向箱子，通过接触把箱子向前推。访客同时起跳。测试按服务端 tick 对齐两端收到的快照，检查站立、离地、起跳切向速度、落回原平台，以及箱子相对平台的位移。输出的步耗时为测试期间快照所采样的服务器物理步耗时。

2026-12-06 在 WSL2 x86_64、Intel Core Ultra 9 285K、GCC 13.3.0、Release 构建上执行 `ctest --test-dir build/jolt-server -R nautilus.jolt_platform --repeat until-fail:3 -V`。三轮均通过，每轮比对 34 个运动快照。平台移动 4.080 米，箱子相对平台前进 4.091 米，跳高 1.183 米，离地时切向速度为 1.991 米/秒，空中向心加速度测得 10.003 米/秒²。三轮快照记录到的最大单步耗时分别为 68.7、94.6 和 68.6 微秒。测量范围为两个角色、一块甲板和一个箱子的模拟步，网络编解码和发送在计时范围之外。

手动运行时使用以下命令，在两个 TCP 连接中分别发送 `JOIN1 <OWNER码>` 和 `JOIN1 <GUEST码>`，每条消息以换行结尾。

```bash
build/jolt-server/games/nautilus/nautilus_server --jolt-platform build/jolt-server/games/nautilus/data 28778
```

每个席位发送 `MOVE 序号 前进 跳跃`。序号从 1 递增，前进取 -1、0 或 1，跳跃取 0 或 1。例如 `MOVE 1 1 0` 持续前进，`MOVE 2 0 1` 停步并请求一次跳跃。JSON 快照包含步号、平台位置和切向、箱子位置、双方位置和速度、平台支撑状态、箱子接触标志和已接收序号。该隔离场景通过协议客户端验收，正常星球玩法仍从原 LAN 入口启动。

## P1 共享球面运动推进与客户端局部预测

`nautilus/surface/planet_motion.hpp` 提供引擎无关的值状态与步进；`nautilus/surface/planet_collision_scene.hpp` 统一地形网格、住宅、资源、建筑和角色圆柱碰撞场景。服务端 Motion Provider 使用权威场景，桌面 Godot 通过 `nautilus_motion_scene_*` C ABI 和 GDExtension 使用独立 Jolt World。预测内核不创建 Game，不提交权威伤害、体力、物品、资源、生产或世界效果；仅更新本机估计状态。地表高度和坡面速度公式也由两端共用。

预测输入为动作准入后的速度、朝向、起跳和闪避描述，固定步长 20ms；TCP/UDP 位置校正携带竖直速度、支撑偏移与剩余二段跳状态。建筑和可见角色碰撞体来自权威快照，本机、死亡和离线角色不作为自身障碍。现有网络历史、快照确认和渲染插值仍留在适配器，P4 再统一。预测场景不足、网络延迟、服务器独占的体力/动作裁决均可能造成纠偏，不保证所有跨平台浮点结果逐位相同。

桌面依赖与既有 Jolt 5.3 一致，无新增下载脚本。浏览器轻客户端不链接 Jolt；原生 Jolt 预测接口仅在本地 SDK 可用的构建中提供。

```bash
cmake --build build/jolt-server --target nautilus_planet_motion_test nautilus_motion_prediction_test nautilus_planet_physics_test nautilus_server -j8
ctest --test-dir build/jolt-server -R 'nautilus\.(planet_motion|motion_prediction|planet_physics|jolt_platform)$' -V
```

原生测试与 Godot 无美术预测测试安排在 CI 的资源准备前；真实联机与弱网仍使用 lan.md 中的实际导出轨迹和测试命令。新增测试结果以 CI 日志为准。

当前地表实现通过 `nautilus/surface/motion_state.hpp` 解释共享 `MotionBodyState` 的局部参考系，起跳速度由 `MotionStep` 的可选请求提交。物理积分和支撑状态由地表适配器更新；没有输入组件的角色同样参与需要的物理推进。共享动作规则不持有 Jolt 或径向高度字段。
