# Jolt 双人移动平台原型

Linux 独立服务器提供可选的 `--jolt-platform` 场景，监听本机回环地址。两个客户端各控制一个席位，服务器每 20 毫秒推进一次 Jolt，每步分两个物理子步，每三步发送同一世界快照。两人均在线时场景推进。

平台从星球赤道的 +X 方向出发，以 2 米/秒沿赤道运动并旋转。星球半径、重力和起跳速度读取 Nautilus 的 `world.yaml`。两个 Jolt Character 和 12 千克的箱子分别按所在位置受到指向星心的加速度。站立和行走使用平台接触点速度，起跳后按自身速度飞行。箱子的移动由胶囊与箱子的接触产生。

## 本地依赖和构建

以下命令供 Linux 或 WSL 手动执行，使用项目已有的 C++ 工具链、yaml-cpp 和 Python 3。SDK 使用 Jolt Physics v5.3.0（MIT），提交 `0373ec0dd762e4bc2f6acdb08371ee84fa23c6db`。如已有该版本的安装目录，直接设置 `CMAKE_PREFIX_PATH`。

```bash
git clone --depth 1 --branch v5.3.0 https://github.com/jrouwe/JoltPhysics.git build/deps/jolt-5.3
cmake -S build/deps/jolt-5.3/Build -B build/jolt-sdk-build \
  -DCMAKE_BUILD_TYPE=Release -DINTERPROCEDURAL_OPTIMIZATION=OFF \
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

## P1 共享球面运动推进（第一步）

`nautilus/actor/planet_motion.hpp` 提供无引擎类型的值状态及 `step_planet_motion`，使用独立的 Jolt World 和调用方传入的地表高度。服务端 Motion Provider 已复用该入口；Godot 预测场景、动作时钟和几何同步仍待接入，不应将此阶段视为完整双端统一。现有 GDScript 预测暂未删除，正式替换须以客户端完整集成测试为前提。

使用上文的 Jolt 构建目录运行：

```bash
cmake --build build/jolt-server --target nautilus_planet_motion_test nautilus_planet_physics_test nautilus_server -j8
ctest --test-dir build/jolt-server -R 'nautilus\.(planet_motion|planet_physics|jolt_platform)$' -V
```

新增测试对两个独立物理场景施加相同已准入的行走与起跳输入，检查脚底位置、朝向、竖直速度、支撑面、落地状态和场景独立性。测试不代表真实 Godot 网络预测或弱网回归。
