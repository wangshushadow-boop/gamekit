# 独立接入与基准

在仓库根目录执行以下命令。每个目录只加载一个目标模块及其必要的公共类型。测试直接调用公开接口，基准使用独立示例数据。各基准的计时范围见对应实现，校验和值用于确认工作量。不同模块的耗时不可横向比较。

```sh
for m in actor movement simulation spatial; do
    cmake -S examples/standalone -B "build/isolated/$m" -DCMAKE_BUILD_TYPE=Release -DMODULE="$m"
    cmake --build "build/isolated/$m" -j2
    ctest --test-dir "build/isolated/$m" --output-on-failure
    "build/isolated/$m/${m}_benchmark"
done
```

| 模块 | 示例工作量 |
| --- | --- |
| Actor | 注册十万个实体并逆序按 ID 查找 |
| Movement | 十万次竖直运动积分和水平平移，落地后按不同蓄力时间起跳 |
| Simulation | 十万帧变长输入，60 Hz 固定步与 64 个对象的 17 Hz 错峰调度 |
| Spatial | 十万次网格更新与精确查询，最多 4,096 个对象 |

## 独立玩法模块

需要 C/C++20 工具链和 yaml-cpp 0.7+。每个构建只加载单个模块，包含独立的 C 接口、C++ 核心、YAML、演示及基准。

```sh
for m in character inventory equipment economy combat ai; do
    cmake -S examples/standalone -B "build/isolated/$m" -DCMAKE_BUILD_TYPE=Release -DMODULE="$m"
    cmake --build "build/isolated/$m" -j2
    ctest --test-dir "build/isolated/$m" --output-on-failure
    "build/isolated/$m/$m/${m}_benchmark"
done
```

[跨模块基准和压测](../../composition/README.md) 使用根工程构建。

## 动作与物理

Action 仅需 C++20。Physics 的默认实现需要在 `CMAKE_PREFIX_PATH` 提供 Jolt 5.3。若仅验证接口替换，可改用下方最后三条命令。

```sh
for m in action physics; do
    cmake -S examples/standalone -B "build/isolated/$m" -DCMAKE_BUILD_TYPE=Release -DMODULE="$m"
    cmake --build "build/isolated/$m" -j2
    ctest --test-dir "build/isolated/$m" --output-on-failure
    "build/isolated/$m/$m/${m}_benchmark"
done
cmake -S examples/standalone -B build/interface -DMODULE=physics -DGAMEKIT_PHYSICS_BACKEND=interface
cmake --build build/interface
ctest --test-dir build/interface --output-on-failure
```

## M5 至 M8 的独立基准记录

Linux x86_64、Xeon Platinum 8573C、GCC 14.2，Release，Jolt 5.3 本地 SDK 使用 -O1。四个构建目录共通过 13 项测试，另用宿主提供的简化匀速后端验证工厂替换。单项基准只测模块，不含网络、引擎、观测采集和游戏主循环。

| 模块 | 本次测量范围 | 耗时 |
| --- | --- | --- |
| Action | 1 万组角色循环 100 轮，检查互斥、缓存、推进和完成 | 共 2.92 ms |
| Combat | 每批 10 万次攻击，30 批 | P50 1.67 ms，P95 2.00 ms |
| AI | 每批 1 万个 NPC，各 16 个候选，30 批完整决策 | P50 1.37 ms，P95 1.53 ms |
| Physics | 1,024 个分离的动态盒体运行 500 步，每步两个子步 | 共 327.26 ms，另验证快照恢复 |

[整场调度和网络压测](../../games/nautilus/docs/scene-stress.md) 单独记录。
