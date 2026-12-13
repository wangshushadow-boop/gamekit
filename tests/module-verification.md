# 历史验证记录

以下结果仅对应各次记录的环境和代码版本。当前验证入口见[仓库级测试](README.md)和[独立接入](standalone/README.md)。

## 2026-12-13 通用模块扩展验收

代码截至 `d576d33`。本次新增 [Water](../modules/world/water/README.md)、[NetworkGraph](../modules/industry/network_graph/README.md)，扩展 12 个基础模块及[交易组合层](../modules/integration/README.md)。以下均为本地结果，关闭游戏构建，未运行 Nautilus 或远程 CI。

| 范围 | 结果 |
| --- | --- |
| WSL2，Ubuntu 24.04.4，GCC 13.3，CMake 3.28.3，Release | 140/140 通过，含 Jolt、RecastNavigation 1.6.0、6 项集成和 2 项压力测试 |
| Windows x64，MSVC 19.38，Ninja，Release | 134/134 通过。物理和导航选择 `interface`，真实后端在 WSL 验证 |
| WSL 独立工程 | 分批运行 `python3 -B tests/standalone/verify.py <模块名...>`，按模块取最后一次结果。53 个模块共 127/127 通过，示例和基准均执行成功 |
| WSL 内存和未定义行为检查 | 20/20 通过。修复了 Recast 细节网格未释放的问题，[分配回收测试](../modules/motion/navigation/tests/recast_memory_test.cpp)在修复前记录 206 次分配、203 次释放，修复后两次计数一致 |
| 关闭测试、游戏和示例 | 设置 `BUILD_TESTING=OFF`、`GAMEKIT_BUILD_GAMES=OFF`、`GAMEKIT_BUILD_EXAMPLES=OFF`，成功构建 `gamekit_water`、`gamekit_network_graph`、`gamekit_trade_api` 和 `gamekit_loadout_api` |

WSL 复现时将本机已有的 Jolt 和 RecastNavigation 安装前缀加入 `CMAKE_PREFIX_PATH`，`B` 指向独立构建目录。Windows 在 x64 开发者命令行中使用 `cmake -S . -G Ninja` 配置，另传 `-DGAMEKIT_PHYSICS_BACKEND=interface -DGAMEKIT_NAVIGATION_BACKEND=interface`，使用本地 yaml-cpp 并启用 `/utf-8`。

```sh
cmake --preset dev -B "$B/dev" -DCMAKE_BUILD_TYPE=Release -DGAMEKIT_BUILD_GAMES=OFF \
  -DGAMEKIT_BUILD_PHYSICS=ON -DGAMEKIT_BUILD_NAVIGATION=ON
cmake --build "$B/dev" -j8
ctest --test-dir "$B/dev" -j6 --output-on-failure --no-tests=error
"$B/dev/tests/stress/assets_stress" 10000 10
"$B/dev/tests/stress/escrow_stress"
```

资产测试完成 21 万条流水、10 万次重试与 20 万次拒绝。托管测试以同一堆货物和同一付款钱包承接一万笔订单，部分交割后恢复快照，逆序重试并结清或撤单，最终交付两万件、结算六万个货币单位，余款和余货均无残留锁定。

专项检查在单独目录使用 GCC，C 和 C++ 的 Release 编译参数均设为 `-O0 -g1 -DNDEBUG -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all`，可执行文件链接参数为 `-no-pie`。构建对应目标后使用以下筛选条件。

```sh
ctest --test-dir "$B/san" --output-on-failure -R '^((network_graph|water|terrain|construction|faction|economy|destruction|ai)\.core|territory\.control|movement\.trajectory|physics\.gravity|navigation\.(core|chunks|recast_memory)|inventory\.reservations|integration\.trade_escrow|stress\.escrow_conservation|objective\.contribution|ai\.(yaml|c_api))$'
```

## 2026-12-13 目录调整验收

提交 `c2420bd` 将引擎实现放在 [engines](../engines/README.md)，换装与交易留在[运行时组合层](../modules/integration/README.md)，独立验证、集成和压测使用[仓库级测试入口](README.md)。以下均为本地结果。

| 范围 | 复现入口 | 结果 |
| --- | --- | --- |
| Windows x64，MSVC 19.38，Ninja，Release，Jolt | `cmake --build build/modules-verify -j 7` 和 `ctest --test-dir build/modules-verify --output-on-failure -j 5` | 158/158 通过 |
| WSL2，Ubuntu 24.04.4，GCC 13.3，Debug | `cmake --preset dev`、`cmake --build --preset dev -j8`、`ctest --preset dev -j5 --output-on-failure` | 152/152 通过，含 5 项集成和 1 项资产守恒测试 |
| 独立接入 | 在 WSL 设置 `CMAKE_PREFIX_PATH=$PWD/build/deps/jolt-install`，用 `python3 tests/standalone/verify.py` 指定除 Navigation 外的 50 个基础模块 | 113/113 通过，示例和基准运行成功。Navigation 另用 `-DGAMEKIT_NAVIGATION_BACKEND=interface` 验证，1/1 通过 |
| 关闭测试和游戏 | `cmake -S . -B build/layout-runtime -DBUILD_TESTING=OFF -DGAMEKIT_BUILD_GAMES=OFF -DGAMEKIT_BUILD_EXAMPLES=OFF -DCMAKE_BUILD_TYPE=Release`，再构建 `gamekit_loadout_api` 和 `gamekit_trade_api` | 两个库均成功生成，未引入仓库级测试 |
| Three.js 示例 | `emcmake cmake -S . -B build/layout-wasm -DCMAKE_BUILD_TYPE=Release -DGAMEKIT_BUILD_GAMES=OFF -DGAMEKIT_BUILD_EXAMPLES=ON`，构建后运行[示例测试](../engines/threejs/examples/README.md) | 7 个 WASM 模块、4 个页面上的 5 组 Chromium 用例通过。输入与场景分级测试通过 |

Windows 使用 Intel Core Ultra 9 285K，在 `build/modules-verify/tests/stress/` 中运行下表程序。耗时按每批统计，单位为毫秒。

| 程序 | 批量 | 样本数 | p50 | p95 | p99 |
| --- | ---: | ---: | ---: | ---: | ---: |
| `loadout_benchmark.exe` | 10,000 个角色 | 30 | 24.8686 | 26.5879 | 26.6504 |
| `trade_benchmark.exe` | 10,000 次交易 | 30 | 4.3879 | 4.7893 | 4.8863 |

`assets_stress.exe 10000 10` 完成 10 轮操作，累计 210,000 条流水、100,000 次重试、200,000 次拒绝，恢复后余额、物品实例和重复请求检查通过。

本机缺少 Recast SDK，未验证 Recast 后端。完整 Nautilus Web 配置在查找 `flatc` 时停止，Godot 配置在查找 FlatBuffers 25.2.10 时停止。已核对 Godot 配置源文件和构建路径，未进行两端联机验收。远端 CI 未触发。

## 2026-12-13 P1–P10 通用模块验收

本轮完成 18 个新模块。临时队伍与公会分别使用独立的 [Organization 实例](../modules/community/organization/tests/organization_test.cpp)，[成就测试](../modules/activities/objective/tests/achievement_test.cpp)验证计数、发现和恢复后只报告一次达成。跨模块事务、联机与持久化由游戏集成测试另行验证。

| 本地环境 | 范围 | 结果 |
| --- | --- | --- |
| WSL2，Ubuntu 24.04.4，GCC 13.3，Release | 每个模块单独复制到空白工程，依次构建、运行 CTest、Demo 和基准 | 本轮 20 个模块，41/41 项测试通过。另有 30 个原有模块通过独立验证 |
| WSL2，GCC 13.3，C++20 | 分别编译公开头文件和 README 示例，核心测试开启 AddressSanitizer 与 UndefinedBehaviorSanitizer | 20 个模块通过，另测成就用例通过 |
| WSL2，GCC 13.3，dev | 根工程，关闭物理，寻路使用接口 | 152/152 通过 |
| Windows，MSVC 19.38，Ninja，Release | 根工程，启用 Jolt，寻路使用接口 | 邮件测试入口显式返回成功后连续复测 5 次通过，全量 158/158 通过 |

本机缺少 Recast SDK，Navigation 仅验证了 `navigation.provider`。以上为本地结果，未触发远端 CI。

### 复现单模块验收与基准

从仓库根目录运行。下表使用 Intel Core Ultra 9 285K、WSL2 x86-64、GCC 13.3 Release 构建的可执行文件逐个测量。每行统计 100 轮，Energy 统计 1,000 步。Organization 的微秒读数已换算成毫秒。峰值 RSS 取整个进程，包含运行时和初始化开销。各模块负载不同，结果只用于同项复测。

```bash
set -e
modules=(vehicle terrain construction destruction energy logistics organization world_event instance
         market contract environment needs research profession population dialogue social mail objective)
CMAKE_BUILD_PARALLEL_LEVEL=4 python3 tests/standalone/verify.py "${modules[@]}"
cmake -S . -B build/p-module-release -DCMAKE_BUILD_TYPE=Release -DGAMEKIT_BUILD_GAMES=OFF
cmake --build build/p-module-release -j10 --target "${modules[@]/%/_benchmark}"
for m in "${modules[@]}"; do
    echo "$m"
    /usr/bin/time -f 'rss_kib=%M' "build/p-module-release/modules/$m/${m}_benchmark"
done
```

| 模块 | 单轮规模 | p50 ms | p95 ms | p99 ms | 峰值 RSS KiB |
| --- | --- | ---: | ---: | ---: | ---: |
| `vehicle` | 一万台四座载具 | 0.300733 | 0.340436 | 0.464248 | 4504 |
| `terrain` | 256 × 256，1,024 块挖填 | 0.070358 | 0.078936 | 0.095409 | 4220 |
| `construction` | 一万个构件连接与拆卸 | 1.82886 | 2.10592 | 2.47878 | 7428 |
| `destruction` | 一万个构件，每批十个 | 0.583308 | 0.630336 | 0.659106 | 4500 |
| `energy` | 一万个负载 | 0.00853 | 0.00858 | 0.038203 | 3920 |
| `logistics` | 一千单，半数取消 | 0.031593 | 0.057475 | 0.171567 | 3956 |
| `organization` | 一万名成员的职级查询 | 0.270374 | 0.293447 | 0.341024 | 4512 |
| `world_event` | 一万场三阶段事件 | 0.25434 | 0.276943 | 0.384989 | 4828 |
| `instance` | 一千个两关挑战 | 0.002817 | 0.003102 | 0.003108 | 3928 |
| `market` | 一千笔挂单、五百次成交 | 0.393606 | 0.452398 | 0.521313 | 3928 |
| `contract` | 一千份委托，半数违约 | 0.018524 | 0.019087 | 0.027987 | 3928 |
| `environment` | 一万个时段 | 0.007743 | 0.007748 | 0.0078 | 3960 |
| `needs` | 一万个需求值 | 0.059887 | 0.065931 | 0.079255 | 3920 |
| `research` | 一千项链式科技，两千次推进 | 0.073529 | 0.080342 | 0.08465 | 3956 |
| `profession` | 一千人各十种职业 | 0.050819 | 0.063219 | 0.10531 | 5280 |
| `population` | 32 类岗位，一万次迁入、就业、离岗与迁出 | 1.22302 | 1.33671 | 1.38717 | 3920 |
| `dialogue` | 一万次选项查询与选择 | 0.129822 | 0.148018 | 0.199812 | 3760 |
| `social` | 一千对申请、接受、查询与解除 | 0.08332 | 0.09306 | 0.119357 | 3924 |
| `mail` | 一千封投递、领取和重复领取 | 0.06123 | 0.074381 | 0.095856 | 3928 |
| `objective` | 一万组计数与发现更新 | 0.012736 | 0.01525 | 0.020947 | 4108 |

### 复现全仓回归

WSL 在根目录依次运行 `cmake --preset dev`、`cmake --build --preset dev -j10` 和 `ctest --preset dev -j5 --output-on-failure`。Windows 使用已配置 Jolt 和 MSVC 的 Release 构建目录，运行 `cmake --build build/modules-verify -j 10` 和 `ctest --test-dir build/modules-verify --output-on-failure -j5`。

## 2026-12-13 九个独立模块与组合验证

本次新增 Interaction、Interest、PerceptionMemory、Objective、Loot、Territory、Quest、Reservation 和 Reputation。九个模块均只依赖 C++20 标准库。Windows 逐个复制模块后使用模块自己的 CMake 入口，WSL 通过 [standalone 工程](standalone/README.md)逐个验证。两端各通过 9 个核心测试和 9 个示例，各运行 9 个独立基准。

| 环境 | 根工程 CTest | 独立 Release CTest |
| --- | --- | --- |
| Windows x64，MSVC 19.38，Ninja，Release，Jolt | 120/120 通过 | 18/18 通过 |
| WSL Ubuntu，GCC 13.3，CMake 3.28.3，Debug，关闭物理 | 114/114 通过 | 18/18 通过 |

- [游戏交互](../games/nautilus/tests/game_test.cpp)覆盖喂食与采摘顺序、好感度、图鉴标记以及非法进度恢复。[归属测试](../games/nautilus/tests/scene_ownership_test.cpp)覆盖认领、转移、放弃、家园关系和存档恢复。
- [订阅测试](../games/nautilus/tests/interest_test.cpp)覆盖距离边界、重新进入、可靠帧和位置通道、交战优先级和最多 512 名观察者。[感知记忆测试](../modules/behavior/perception_memory/tests/perception_memory_test.cpp)覆盖零刻度、线索新旧与搜索期限。
- [组合示例](integration/quest_rewards/README.md)验证 Objective、Quest、Reservation 和 Loot。旧凭证、其他持有人的凭证、目标未完成、随机样本不足和重复提交均不能获得奖励。
- 两套配置均使用 Navigation 的 `interface` 后端。当前 WSL 缺少联机服务端所需的 LibDataChannel 与 FlatBuffers 开发包，未编译完整联机服务端，也未验证网络传输。结果均为本地实测。

沿用已配置的本地依赖和构建目录复测。Windows 使用 x64 开发环境，编译选项包含 `/utf-8`。

```sh
# WSL
cmake --preset dev
cmake --build --preset dev -j 10 -- -k
ctest --preset dev -j 5 --no-tests=error
CMAKE_BUILD_PARALLEL_LEVEL=6 python3 -B -u tests/standalone/verify.py interaction interest perception_memory objective loot territory quest reservation reputation
```

```powershell
cmake -S . -B build/modules-verify
cmake --build build/modules-verify -j 8 -- -k 8
ctest --test-dir build/modules-verify -j 5 --output-on-failure --no-tests=error
foreach ($m in 'interaction','interest','perception_memory','objective','loot','territory','quest','reservation','reputation') {
    & "build/modules-verify/modules/$m/$($m)_benchmark.exe"
}
```

基准在 Intel Core Ultra 9 285K 上运行。Windows 记录根工程 Release 复测，WSL 记录独立 Release 工程。部分测试期间有并发构建，单次耗时仅供复现，不作为性能门槛。

| 模块 | 工作量 | Windows | WSL |
| --- | --- | --- | --- |
| Interaction | 1,000 个候选，1,000 次查询 | 2.1216 ms | 1.76086 ms |
| Interest | 128、512、2,048 个候选，各 100 轮 | 0.7875 / 4.9331 / 28.0544 ms | 0.580134 / 2.75047 / 12.6377 ms |
| PerceptionMemory | 1 万个观察者，100 万次循环 | 17.8535 ms | 17.6695 ms |
| Objective | 100 万次事件 | 1.0404 ms | 1.44327 ms |
| Loot | 100 批，每批 1 万轮 | 22.0331 ms | 14.8389 ms |
| Territory | 1 万块领地，20 万次占领 | 43.221 ms | 29.523 ms |
| Quest | 1 万个任务，100 万次完成 | 2.3682 ms | 6.70039 ms |
| Reservation | 每轮 1,000 次预约，100 轮的 P50 / P95 / P99 | 60.7 / 63.8 / 80.8 µs | 33.439 / 39.304 / 48.95 µs |
| Reputation | 1 万个声望值，100 万次变化 | 2.6599 ms | 2.48824 ms |

## 2026-12-12 七个独立模块与 Nautilus 接入验证

七个新模块分别复制到空白工程。Windows 直接使用各模块的 CMake 入口，WSL 使用 [standalone 消费工程](standalone/README.md)。两端均启用 Release，各通过 7 个核心测试和 7 个示例，7 个独立基准均退出成功。核心只依赖 C++20 标准库。

| 本地环境 | 根工程 CTest | 独立 CTest |
| --- | --- | --- |
| Windows x64，MSVC 19.38，Ninja，Release，启用 Jolt | 101/101 通过 | 14/14 通过 |
| WSL Ubuntu，GCC 13.3，CMake 3.28.3，Debug，关闭物理 | 95/95 通过 | 14/14 通过 |

根工程也覆盖了 AccessControl。Nautilus 的[组织回归](../games/nautilus/tests/scene_ownership_test.cpp)检查普通成员持有全部资产权限时仍无权移除领导者，以及成员和邀请在读档后保持一致。[系统边界回归](../games/nautilus/tests/system_boundaries_test.cpp)检查果丛在倍率 0 和 2 下的进度，以及普通资源独立计时。两套缓存均使用 Navigation 的 `interface` 配置。未构建 Linux 联机服务端，当前环境未找到 LibDataChannel 和 FlatBuffers 开发包，组织字段的网络输出尚未联机验证。

以下命令沿用已配置的本地构建目录。Windows 命令在 x64 开发者环境执行，编译选项包含 `/utf-8`。

```sh
# WSL
cmake --preset dev
cmake --build --preset dev -j 8 -- -k
ctest --preset dev -j 5 --no-tests=error
CMAKE_BUILD_PARALLEL_LEVEL=6 python3 -B -u tests/standalone/verify.py organization faction spawn significance weather growth placement

# Windows
cmake -S . -B build/modules-verify
cmake --build build/modules-verify -j 8 -- -k 8
ctest --test-dir build/modules-verify -j 5 --output-on-failure --no-tests=error
```

基准在 Intel Core Ultra 9 285K 上各运行一次。表中 P50 为 100 轮的单批中位耗时，其余为总耗时。测量时有并发构建，仅供复现和核对工作量。

| 模块 | 工作量 | Windows | WSL |
| --- | --- | --- | --- |
| Organization | 每批 1 万成员，P50 | 323.2 µs | 271.276 µs |
| Faction | 100 个阵营，每批 1 万次查询，P50 | 474 µs | 282.195 µs |
| Spawn | 1 万点位，100 万轮 | 114.966 ms | 97.8437 ms |
| Significance | 4 个观察者，每批 1 万个对象，P50 | 53.5 µs | 51.585 µs |
| Weather | 100 万次查询 | 21.3972 ms | 26.1403 ms |
| Growth | 1 万个对象推进 100 轮，收获 50 万次 | 7.0117 ms | 6.86035 ms |
| Placement | 圆心距和平面检查各 10 万次 | 0.2887 / 11.508 ms | 0.19471 / 15.6517 ms |

## 2026-12-12 新增四个模块的本地验证

StatusEffect、Production 和 Ability 均通过核心用例、示例、YAML 配置测试和独立基准。Navigation 使用 `interface` 配置，通过 `navigation.provider`，覆盖空世界、共享网格、切换失败保留旧网格及路径版本隔离。本机缺少 RecastNavigation 1.6 SDK，尚未运行 `navigation.core`、`navigation.demo` 和 `navigation_benchmark`。后端复核命令见 [Navigation 接入说明](../modules/motion/navigation/README.md)。

| 环境 | 根工程 CTest，含 Nautilus | 独立 Release 工程 |
| --- | --- | --- |
| Windows x64，MSVC 19.38，Ninja | Release，启用 Jolt，85/85 通过 | 关闭三个模块的 YAML，含导航接口，7/7 通过 |
| WSL，GCC 13.3 | Debug，关闭物理后端，79/79 通过 | 使用系统 yaml-cpp，含导航接口，10/10 通过 |

修复了 StatusEffect 和 Production 的示例、基准与测试源码中的换行符。新增回归覆盖多来源撤销后保留冷却和充能、时间推进后旧激活计划失效，以及 Nautilus 中装备实例和角色固有能力的授予范围。

| 独立基准 | 工作量与结果 | Windows 单次耗时 | WSL 单次耗时 |
| --- | --- | --- | --- |
| `status_effect_benchmark` | 1 万个集合推进 500 步，产生 11 万个事件 | 54.7933 ms | 35.1617 ms |
| `production_benchmark` | 队列容量 8，处理 8 万个任务 | 67.6734 ms | 28.3906 ms |
| `ability_benchmark` | 1 万个集合推进 100 步，提交 14 万次 | 27.7821 ms | 15.7896 ms |

基准只记录单次运行结果。两套根工程沿用下节的本地依赖配置，配置时均追加 `-DGAMEKIT_BUILD_NAVIGATION=ON -DGAMEKIT_NAVIGATION_BACKEND=interface`。独立构建按[独立工程说明](standalone/README.md)选取四个模块，Windows 配置时另加 `-DCMAKE_TRY_COMPILE_CONFIGURATION=Release`。在各自独立构建目录执行 `<模块名>/<模块名>_benchmark`。

```sh
# Windows 开发者终端
cmake --build build/modules-verify -j 10
ctest --test-dir build/modules-verify -j 5 --output-on-failure --no-tests=error

# WSL
cmake --build --preset dev -j 8
ctest --preset dev -j 5 --no-tests=error
```

## 12 个模块重构后的本地验证

以下结果分别来自不同构建配置，存在重叠，不能相加作为独立用例数。

| 环境 | 范围 | 结果 |
| --- | --- | --- |
| Windows x64，MSVC 19.38，CMake 3.31.8，Ninja，Release | 根工程启用 Jolt 5.3，含组合层和 Nautilus | 75/75 通过 |
| WSL Ubuntu 24.04，GCC 13.3，CMake 3.28.3，Debug | `dev` 预设，物理后端关闭 | 69/69 通过 |
| 同一 WSL 环境，Release | 独立临时工程，使用系统 yaml-cpp 和本地 Jolt 5.3 | 12 个模块共 33/33 通过，含 12 个示例，12 个基准均正常退出 |
| 同一 WSL 环境，Release | Physics 仅接口，Character 关闭 YAML | 两个配置各通过 1 项测试 |

本轮补充了时间和数值边界、索引与句柄失效、快照恢复失败、状态隔离和交易回滚等用例。Windows 组合层另运行 `build/modules-verify/tests/stress/assets_stress.exe 10000 10`，完成 10 万次重复请求、20 万次拒绝，最终流水 21 万条。基准在此仅验证能否运行和通过内置校验，不作为性能达标结论。

```sh
# WSL，在仓库根目录运行
cmake --preset dev
cmake --build --preset dev -j 10
ctest --preset dev -j 6
CMAKE_PREFIX_PATH="$PWD/build/deps/jolt-install" CMAKE_BUILD_PARALLEL_LEVEL=6 python3 tests/standalone/verify.py
```

```powershell
# Windows x64 开发者 PowerShell，使用本地 yaml-cpp 和 build/deps/jolt-5.3 源码缓存
$env:CL = '/utf-8'
cmake -S . -B build/modules-verify -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON -DGAMEKIT_BUILD_PHYSICS=ON -DGAMEKIT_SIMULATION_EXECUTOR=ON "-DCMAKE_PREFIX_PATH=$PWD/build/deps/yaml-install" -DCMAKE_TRY_COMPILE_CONFIGURATION=Release -DGENERATE_DEBUG_SYMBOLS=OFF
cmake --build build/modules-verify -j 12
ctest --test-dir build/modules-verify -j 5 --output-on-failure --no-tests=error
```

## 早期独立工程验证

旧版验证使用 Linux x86_64、GCC 14.2、Release。分别复制单个模块和独立示例工程，仅 Movement、Spatial 额外带入 `common/`。12 个模块均完成构建和基准运行，独立测试通过 33 项。启用 Jolt 的根工程原生回归通过 73 项，其中包含模块测试。另用 2,000 条实体记录重建不同格宽的 Spatial 索引，30 组精确范围查询结果一致。引擎端和 Web 端需分别以对应集成测试为准。


### 2026-12-12 模块重构复测

Linux x86_64，GCC 14.2，Xeon Platinum 8573C。独立工程使用 Release，根工程启用 Jolt 5.3，使用 `-O1 -DNDEBUG`。独立工程与根工程有重复用例，数量不相加。

- 逐个复制模块与独立工程，只有 Movement 和 Spatial 同时复制 `common/`。12 个示例、12 个基准均可分别运行。独立 CTest 通过 37 项，根工程 CTest 通过 78 项。
- Actor、Action、Movement、AI 的核心测试通过 AddressSanitizer 与 UndefinedBehaviorSanitizer。环境不支持 LeakSanitizer，本轮禁用泄漏检测。
- `assets_stress 10000 20` 验证 1 万个角色、41 万条流水、20 万次重试和 40 万次拒绝，检查了恢复后的资产守恒与幂等性。
- 按[场景压测](../games/nautilus/tests/scene_stress.cpp)运行 `64 16 1500 8 0 1`。1,024 名模拟玩家、6,464 个角色，验证 1,025,424 条移动确认和 2,048 次迁移。30 秒内完成 64,089 / 96,000 个计划实例步。忙碌实例跳过调度，耗时 P95 为 30.30 ms，未持续达到 50 Hz。
- WebRTC 测试覆盖 8 个实例、4 类场景、64 个客户端，全部收到输入确认且完成资产往返，期间无断连。
