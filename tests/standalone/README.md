# 独立接入与基准

## 全部独立模块

使用模块名选择基础模块。需要多模块协作的 `modules/integration/` 由[集成测试](../README.md)验证。

在仓库根目录运行 `python3 tests/standalone/verify.py`。脚本为每个模块建立独立临时工程，只复制该模块、消费端 CMake 文件及其声明的仓库内依赖。默认配置需要可用的 C/C++20 工具链、CMake 3.20+、CTest、yaml-cpp 0.7+、Jolt 5.3 和 RecastNavigation 1.6。通过 `CMAKE_PREFIX_PATH` 指定本地 SDK，`CMAKE_BUILD_PARALLEL_LEVEL` 控制构建并行度。

脚本检查 `<模块>.core` 和 `<模块>.demo` 已启用，运行该工程的全部 CTest 用例，再单独运行 Release 基准。某个模块失败时继续检查其他模块，最终返回非零退出码。临时目录自动清理，保留测量结果时请重定向标准输出和错误输出。独立构建采用各模块默认选项，根工程另行验证可选加载器、执行器和组合层。

也可指定一组模块，只需准备所选模块的依赖。脚本为每个模块单独创建空白工程。

```sh
python3 tests/standalone/verify.py organization faction spawn significance weather growth placement
python3 tests/standalone/verify.py interaction interest perception_memory objective loot territory quest reservation reputation
```

## 单个模块

源码放在 `modules/<分类>/<模块名>/`。在仓库根目录用模块名选择，例如 `modules/runtime/actor/` 对应 `-DMODULE=actor`。每次只构建一个模块，使用 CMake 3.20+ 和 C++20 工具链。测试中的 `<模块>.demo` 会带上所需配置运行示例。基准使用独立入口。

```sh
m=actor
b="build/isolated/$m"
cmake -S tests/standalone -B "$b" -DMODULE="$m" -DCMAKE_BUILD_TYPE=Release
cmake --build "$b" -j2
ctest --test-dir "$b" --output-on-failure --no-tests=error
"$b/$m/${m}_benchmark"
```

| 模块 | 额外依赖 |
| --- | --- |
| actor、action | 无 |
| vehicle、terrain、water、construction、destruction、network_graph、energy、logistics | 仅依赖 C++20 标准库 |
| world_event、instance、market、contract | 仅依赖 C++20 标准库 |
| environment、needs、research、profession | 仅依赖 C++20 标准库 |
| population、dialogue、social、mail | 仅依赖 C++20 标准库 |
| ability | 核心仅依赖标准库，使用 `-DGAMEKIT_ABILITY_YAML=OFF` 可关闭 yaml-cpp 模板加载器 |
| status_effect | 核心仅依赖标准库，使用 `-DGAMEKIT_STATUS_EFFECT_YAML=OFF` 可关闭 yaml-cpp 模板加载器 |
| organization、faction、spawn、significance、weather、growth、placement | 仅依赖 C++20 标准库 |
| interaction、interest、perception_memory、objective | 仅依赖 C++20 标准库 |
| loot、territory、quest、reservation、reputation | 仅依赖 C++20 标准库 |
| access_control | 仅依赖 C++20 标准库，权限位和组织成员信息由宿主提供 |
| production | 核心仅依赖标准库，使用 `-DGAMEKIT_PRODUCTION_YAML=OFF` 可关闭 yaml-cpp 配方加载器 |
| movement、spatial | 仓库的 `common/` 值类型和数学函数 |
| simulation | 核心无额外依赖，启用 `-DGAMEKIT_SIMULATION_EXECUTOR=ON` 时需要系统线程库 |
| character | 纯数值核心用 `-DGAMEKIT_CHARACTER_YAML=OFF`，默认加载器和 C API 需要 yaml-cpp 0.7+ |
| combat、ai、inventory、equipment、economy | 核心仅依赖标准库，默认启用原生 C API。按需开启 `GAMEKIT_<大写模块名>_YAML`，加载器需要 yaml-cpp 0.7+ |
| physics | 默认使用 Jolt 5.3，通过 `CMAKE_PREFIX_PATH` 指定本地 SDK |
| navigation | 默认使用 [RecastNavigation 1.6](../../modules/motion/navigation/README.md)，仅链接 Recast 和 Detour |

仅验证后端替换接口时，使用 `-DMODULE=physics -DGAMEKIT_PHYSICS_BACKEND=interface` 或 `-DMODULE=navigation -DGAMEKIT_NAVIGATION_BACKEND=interface`。这两种配置均跳过默认后端的示例和基准。[跨模块压测](../../modules/integration/README.md)使用根工程。

## M5 至 M8 历史基准记录

Linux x86_64、Xeon Platinum 8573C、GCC 14.2，Release，Jolt 5.3 本地 SDK 使用 -O1。四个构建目录共通过 13 项测试，另用宿主提供的简化匀速后端验证工厂替换。单项基准只测模块，不含网络、引擎、观测采集和游戏主循环。

| 模块 | 本次测量范围 | 耗时 |
| --- | --- | --- |
| Action | 1 万组角色循环 100 轮，检查互斥、缓存、推进和完成 | 共 2.92 ms |
| Combat | 每批 10 万次攻击，30 批 | P50 1.67 ms，P95 2.00 ms |
| AI | 每批 1 万个 NPC，各 16 个候选，30 批完整决策 | P50 1.37 ms，P95 1.53 ms |
| Physics | 1,024 个分离的动态盒体运行 500 步，每步两个子步 | 共 327.26 ms，另验证快照恢复 |

[整场调度](../../games/nautilus/tests/scene_stress.cpp)和[网络压测](../../games/nautilus/tests/rtc_stress.py)单独记录。
