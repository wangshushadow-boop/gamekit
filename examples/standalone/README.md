# 独立接入与基准

在仓库根目录选择模块。每次只构建一个模块，使用 CMake 3.20+ 和 C++20 工具链。测试中的 `<模块>.demo` 会带上所需配置运行示例。基准使用独立入口。

```sh
m=actor
b="build/isolated/$m"
cmake -S examples/standalone -B "$b" -DMODULE="$m" -DCMAKE_BUILD_TYPE=Release
cmake --build "$b" -j2
ctest --test-dir "$b" --output-on-failure --no-tests=error
"$b/$m/${m}_benchmark"
```

| 模块 | 额外依赖 |
| --- | --- |
| actor、action | 无 |
| movement、spatial | 仓库的 `common/` 值类型和数学函数 |
| simulation | 核心无额外依赖，启用 `-DGAMEKIT_SIMULATION_EXECUTOR=ON` 时需要系统线程库 |
| character | 纯数值核心用 `-DGAMEKIT_CHARACTER_YAML=OFF`，默认加载器和 C API 需要 yaml-cpp 0.7+ |
| combat、ai、inventory、equipment | 核心仅依赖标准库，默认启用原生 C API。按需开启 `GAMEKIT_COMBAT_YAML`、`GAMEKIT_AI_YAML`、`GAMEKIT_INVENTORY_YAML` 或 `GAMEKIT_EQUIPMENT_YAML`，加载器需要 yaml-cpp 0.7+ |
| economy | C 编译器、yaml-cpp 0.7+ |
| physics | 默认使用 Jolt 5.3，通过 `CMAKE_PREFIX_PATH` 指定本地 SDK |

仅验证物理接口替换时，可配置 `-DMODULE=physics -DGAMEKIT_PHYSICS_BACKEND=interface`，该模式不构建默认后端的示例和基准。[跨模块压测](../../composition/README.md)使用根工程。

## M5 至 M8 历史基准记录

Linux x86_64、Xeon Platinum 8573C、GCC 14.2，Release，Jolt 5.3 本地 SDK 使用 -O1。四个构建目录共通过 13 项测试，另用宿主提供的简化匀速后端验证工厂替换。单项基准只测模块，不含网络、引擎、观测采集和游戏主循环。

| 模块 | 本次测量范围 | 耗时 |
| --- | --- | --- |
| Action | 1 万组角色循环 100 轮，检查互斥、缓存、推进和完成 | 共 2.92 ms |
| Combat | 每批 10 万次攻击，30 批 | P50 1.67 ms，P95 2.00 ms |
| AI | 每批 1 万个 NPC，各 16 个候选，30 批完整决策 | P50 1.37 ms，P95 1.53 ms |
| Physics | 1,024 个分离的动态盒体运行 500 步，每步两个子步 | 共 327.26 ms，另验证快照恢复 |

[整场调度和网络压测](../../games/nautilus/docs/scene-stress.md) 单独记录。
