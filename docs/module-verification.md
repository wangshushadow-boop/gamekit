# 通用模块实现与验收

## 实现与验收细则

- **依赖边界**　业务模块之间禁止直接或间接包含对方的头文件、链接对方的库、持有对方的管理器或读取对方的存储。模块不得反向依赖游戏、组合层、引擎适配层或示例。`common/` 只提供中立的值类型和数学工具。第三方依赖需明确用途，物理与寻路后端的具体类型不得进入公开接口。
- **状态归属**　宿主显式提供时间、随机采样和世界查询，并负责提交计算结果。禁止全局可变业务状态。管理型模块应支持多个独立实例，每份权威数据只有一个写入方。公开接口应明确只读视图的借用期限、线程约束和编号作用域，防止调用方绕过接口破坏内部索引或互斥关系。
- **恢复与重建**　权威状态需要可验证的快照和恢复路径。明确快照对实例、配置或场景结构的限制，恢复失败时保留原状态。宿主持有的值由宿主保存。缓存和索引可从权威数据重建，重建前后的结果应一致。
- **配置校验**　玩法参数通过配置、值对象或策略注入。YAML 文件使用 UTF-8 编码和中文字段注释，拒绝未知字段、重复键、缺失必填项及非法数值。热更新先验证候选配置再替换，固定步内避免反复解析文件。
- **跨模块一致性**　[组合层](../modules/integration/README.md)或[游戏层](../games/nautilus/)负责操作顺序、权限校验、失败回滚和请求幂等性。例如，换装时需同时核对物品归属、槽位占用和属性修正，任一步失败都不能留下部分生效的结果。
- **验证与接入**　每个模块提供设计说明、可运行示例、独立测试和可复现的性能基准。测试覆盖非法输入、实例隔离、边界值和失败路径。有状态模块还要验证恢复或重建。游戏通过同一套公开接口接入，移除重复规则和旧入口。

## 统一使用规范

- C++ 目标为 `gamekit::<模块名>`，示例和基准各自使用 `<模块名>_demo` 与 `<模块名>_benchmark`。测试使用 `<模块名>.core` 和 `<模块名>.demo`。
- 模板使用 `load_template`。带错误信息的值查询以 `Result<T>` 返回，先判断成功再读取 `value`。C 接口以零表示成功。
- 需要恢复的状态使用 `capture` 和 `restore`。C++ 的 `restore` 成功返回 `true`，失败返回 `false` 且保留原状态。需要区分错误原因时可传入错误码指针。只读查询与恢复快照分开。
- 计算模块直接接收值、配置或只读切片。无持久状态的模块不提供空实现。模块特有的恢复前提和返回类型见相应 README。

## 模块职责与检查范围

下表说明各模块的职责与关键约束。构建、回归和压测的验证范围见下方记录。

| 模块 | 状态与职责 | 关键约束 |
| --- | --- | --- |
| [Actor](../modules/runtime/actor/docs/design.md) | 实体注册表、编号索引和控制权绑定 | 身份和控制权只读，注册表在绑定、插入、替换和恢复时保证玩家与会话唯一 |
| [Simulation](../modules/runtime/simulation/docs/design.md) | 每个时间域独立维护时钟，按轮分配预算，按需启用执行器 | 宿主提供耗时，时钟只接受相同配置的快照 |
| [Movement](../modules/motion/movement/docs/design.md) | 运动积分、曲线与位移计算 | 游戏层负责目标查询、动作优先级与提交 |
| [Spatial](../modules/motion/spatial/docs/design.md) | 宿主提供实体和位置，网格按场景重建 | 索引可重建，无需重复保存实体状态 |
| [Character](../modules/progression/character/docs/design.md) | 宿主提供编号，角色管理器维护属性、成长、资源与修正 | 批量创建和修正整体提交，恢复时重算派生值，查询快照写时复制 |
| [Inventory](../modules/items/inventory/docs/design.md) | 容器、物品实例、数量、位置和归属 | 恢复时校验编号、格位、容量和重量，跨库存编号由宿主协调 |
| [Equipment](../modules/items/equipment/docs/design.md) | 槽位布局、实例占用及属性修正描述 | 只引用物品编号，按已注册的布局和模板恢复 |
| [Economy](../modules/trade/economy/docs/design.md) | 钱包、报价、结算、流水及幂等记录 | 交付由外部回调执行，恢复账务时不重复交付 |
| [AccessControl](../modules/community/access_control/docs/design.md) | 每个资源集合独立管理所有者、访问范围、授权和版本 | 检查授权边界、组织关系、过期修改和快照回滚 |
| [Organization](../modules/community/organization/docs/design.md) | 每个管理器持有组织、成员角色和待处理邀请 | 每个组织恰有一名领导者，恢复失败时原状态不变 |
| [Faction](../modules/community/faction/docs/design.md) | 按规则构造只读关系表 | 检查单向与双向规则、冲突和未知阵营 |
| [Spawn](../modules/runtime/spawn/docs/design.md) | 生成池持有点位占用和下一次可用时间 | 检查尝试上限、权重边界、满员和恢复一致性 |
| [Significance](../modules/runtime/significance/docs/design.md) | 宿主持有上次分级并提供观察距离 | 检查跨档切换、滞回边界和强制完整更新 |
| [Weather](../modules/world/weather/docs/design.md) | 只读天气序列，宿主持有绝对时间 | 检查周期边界、采样顺序和大步数 |
| [Growth](../modules/world/growth/docs/design.md) | 宿主持有剩余秒数，周期规则只读 | 检查暂停、加速、阶段边界和采后重置 |
| [Placement](../modules/industry/placement/docs/design.md) | 对候选位置和障碍进行无状态计算 | 检查相切、旋转、净距及外部圆心距离 |
| [Interaction](../modules/behavior/interaction/docs/design.md) | 无状态，候选和查询条件由宿主提供 | 检查距离边界、优先级、指定目标失效与同分顺序 |
| [Interest](../modules/runtime/interest/docs/design.md) | 每个观察者独立维护订阅和等待时间 | 检查边界滞回、重入、优先级、周期对齐与预算公平性 |
| [PerceptionMemory](../modules/behavior/perception_memory/docs/design.md) | 每个实例按值保留一个目标的观测线索 | 检查零刻度、过期线索、禁止转发和重新观测 |
| [Objective](../modules/activities/objective/docs/design.md) | 单项目标持有计数或发现集合 | 检查累加饱和、重复发现、非法标记和快照恢复 |
| [Loot](../modules/items/loot/docs/design.md) | 只读掉落规则，宿主提供随机样本 | 检查概率与数量边界、互斥分组和输入失败 |
| [Territory](../modules/community/territory/docs/design.md) | 每个管理器持有领地归属和未完成的争夺 | 检查重复认领、争夺中断、归属变化和快照一致性 |
| [Quest](../modules/activities/quest/docs/design.md) | 每份日志持有任务状态和完成记录 | 检查非法转换、重复完成与恢复一致性 |
| [Reservation](../modules/runtime/reservation/docs/design.md) | 每个实例维护资源容量及有效预约 | 检查容量耗尽、到期、重复释放和恢复失败 |
| [Reputation](../modules/community/reputation/docs/design.md) | 按规则维护声望值，等级从阈值推导 | 检查上下限、跨级变更与快照校验 |
| [Production](../modules/industry/production/docs/design.md) | 冻结材料、产物与耗时，单工位队列管理任务排期 | 过期操作拒绝提交，宿主协调库存和领取权限 |
| [Action](../modules/battle/action/docs/design.md) | 每组独立时钟、授权标签和输入缓存 | 组间互斥在启动和整组恢复时统一检查 |
| [Ability](../modules/battle/ability/docs/design.md) | 每个持有者独占能力来源、冷却和充能 | 预览不扣费，重复提交和过期计划被拒绝，恢复失败保留原集合 |
| [StatusEffect](../modules/battle/status_effect/docs/design.md) | 每个目标独占效果实例、层数和周期时钟 | 同刻先触发后过期，恢复失败保留原集合 |
| [Combat](../modules/battle/combat/docs/design.md) | 无状态命中、伤害、暴击与有序减伤 | 宿主提供采样并提交实际资源变化 |
| [AI](../modules/behavior/ai/docs/design.md) | 无状态感知、选敌、行为评分和批量决策 | 行为表外置，宿主提供事实、标记和行为编号并执行结果 |
| [Physics](../modules/motion/physics/docs/design.md) | 每个场景独占物理世界，后端可替换 | 符合场景内回滚要求。Jolt 快照仅适用于同一世界且碰撞体结构未变的期间 |
| [Navigation](../modules/motion/navigation/docs/design.md) | 共享只读网格，每个世界独占查询工作区 | 重建失败保留原网格，区分部分路径和预算耗尽。已验证接口，Recast 后端待验证 |
| [Vehicle](../modules/motion/vehicle/docs/design.md) | 座位占用、换座、驾驶资格交接 | 两名角色争同一座位只有一人成功，交接失败保留原驾驶员 |
| [Terrain](../modules/world/terrain/docs/design.md) | 高度网格、双线性采样、矩形挖填 | 整块检查高程范围，任一点越界或溢出时地形不变 |
| [Construction](../modules/industry/construction/docs/design.md) | 指定插槽吸附、单父支撑与拆卸 | 占用插槽不能再次连接，有子构件时拒绝拆除支撑 |
| [Destruction](../modules/industry/destruction/docs/design.md) | 局部构件耐久、批量损坏与失效清单 | 一批内相同构件只扣一次耐久，已失效构件不会再次报告 |
| [Energy](../modules/industry/energy/docs/design.md) | 单步发电、供电、充放电和弃电 | 按需求顺序分配，供电与剩余能量守恒 |
| [Logistics](../modules/industry/logistics/docs/design.md) | 运力占用、在途配送、到达与取消 | 取消或确认到达后只释放一次运力，货物交付由宿主提交 |
| [WorldEvent](../modules/activities/world_event/docs/design.md) | 按绝对刻度触发、切换阶段和结束 | 跨步补齐所有阶段，重复推进不再发出结束通知 |
| [Instance](../modules/activities/instance/docs/design.md) | 队伍准入、关卡进度与代次重置 | 副本重置后，旧代次请求不能改变新挑战 |
| [Market](../modules/trade/market/docs/design.md) | 买卖挂单、价格与时间优先撮合、撤单 | 结算回调失败保留订单，部分成交后只能撤回余量 |
| [Contract](../modules/trade/contract/docs/design.md) | 交付回执、履约与到期违约 | 同号交付不重复累计，截止刻度起拒绝新交付 |
| [Environment](../modules/world/environment/docs/design.md) | 按时段累计低于和高于安全区间的暴露量 | 分别统计两侧读数与阈值的差值乘以时长，避免冷热相互抵消 |
| [Needs](../modules/progression/needs/docs/design.md) | 按速率和时间推进有界需求值 | 在相同速率下，分步和一次推进得到相同的饱和结果 |
| [Research](../modules/progression/research/docs/design.md) | 前置依赖、研究进度与解锁 | 发现依赖环时拒绝建树，已解锁节点不重复通知 |
| [Profession](../modules/progression/profession/docs/design.md) | 多职业学习、熟练度和等级 | 职业分别学习和练习，达到该职业末级阈值后封顶 |
| [Population](../modules/world/population/docs/design.md) | 迁入迁出、岗位容量和就业 | 分配人数同时受剩余岗位和未就业人口限制 |
| [Dialogue](../modules/behavior/dialogue/docs/design.md) | 对话分支、可选项与结束判定 | 区分没有满足条件的选项与对话正常结束 |
| [Social](../modules/community/social/docs/design.md) | 好友申请、解除关系与屏蔽 | 双向好友关系和单向屏蔽分别校验 |
| [Mail](../modules/community/mail/docs/design.md) | 投递、附件领取与重试 | 交付失败可以重试，成功后不再发放 |

### 关键回归用例

- [Actor](../modules/runtime/actor/tests/actor_test.cpp) 在编译期禁止直接改号、修改已发布的控制权和整行赋值。运行时验证替换、重复编号、重复玩家和会话、非法控制权、恢复失败原表不变，以及独占组件的插入和移除。
- [Movement](../modules/motion/movement/tests/movement_test.cpp) 验证冲量、距离限幅和曲线插值。[游戏运动策略](../games/nautilus/tests/motion_policy_test.cpp)在缺少提交回调时保留位姿、起跳请求、接近预算、外力和自主位移。补齐提交端口后只推进一次。[游戏固定步测试](../games/nautilus/tests/actor_simulation_test.cpp) 同时检查输入队列和动作状态未被提前消费。
- [Simulation](../modules/runtime/simulation/tests/simulation_test.cpp) 验证非法预算被拒绝、无效快照不污染现有时钟，以及 50 Hz 时钟恢复 15 ms 余量后再输入 5 ms 恰好推进一步。另用一万次变长输入对照连续推进与恢复后的结果。

## 2026-12-13 目录调整验收

提交 `c2420bd` 将引擎实现放在 [engines](../engines/README.md)，换装与交易留在[运行时组合层](../modules/integration/README.md)，独立验证、集成和压测使用[仓库级测试入口](../tests/README.md)。以下均为本地结果。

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

本轮完成 18 个新模块。临时队伍与公会分别使用独立的 [Organization 实例](../modules/community/organization/tests/organization_test.cpp)，[成就测试](../modules/activities/objective/tests/achievement_test.cpp)验证计数、发现和恢复后只报告一次达成。跨模块事务、联机与持久化随 [G1–G10](roadmap.md#nautilus-业务集成) 验收。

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

本次新增 Interaction、Interest、PerceptionMemory、Objective、Loot、Territory、Quest、Reservation 和 Reputation。九个模块均只依赖 C++20 标准库。Windows 逐个复制模块后使用模块自己的 CMake 入口，WSL 通过 [standalone 工程](../tests/standalone/README.md)逐个验证。两端各通过 9 个核心测试和 9 个示例，各运行 9 个独立基准。

| 环境 | 根工程 CTest | 独立 Release CTest |
| --- | --- | --- |
| Windows x64，MSVC 19.38，Ninja，Release，Jolt | 120/120 通过 | 18/18 通过 |
| WSL Ubuntu，GCC 13.3，CMake 3.28.3，Debug，关闭物理 | 114/114 通过 | 18/18 通过 |

- [游戏交互](../games/nautilus/tests/game_test.cpp)覆盖喂食与采摘顺序、好感度、图鉴标记以及非法进度恢复。[归属测试](../games/nautilus/tests/scene_ownership_test.cpp)覆盖认领、转移、放弃、家园关系和存档恢复。
- [订阅测试](../games/nautilus/tests/interest_test.cpp)覆盖距离边界、重新进入、可靠帧和位置通道、交战优先级和最多 512 名观察者。[感知记忆测试](../modules/behavior/perception_memory/tests/perception_memory_test.cpp)覆盖零刻度、线索新旧与搜索期限。
- [组合示例](../tests/integration/quest_rewards/README.md)验证 Objective、Quest、Reservation 和 Loot。旧凭证、其他持有人的凭证、目标未完成、随机样本不足和重复提交均不能获得奖励。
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

七个新模块分别复制到空白工程。Windows 直接使用各模块的 CMake 入口，WSL 使用 [standalone 消费工程](../tests/standalone/README.md)。两端均启用 Release，各通过 7 个核心测试和 7 个示例，7 个独立基准均退出成功。核心只依赖 C++20 标准库。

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

基准只记录单次运行结果。两套根工程沿用下节的本地依赖配置，配置时均追加 `-DGAMEKIT_BUILD_NAVIGATION=ON -DGAMEKIT_NAVIGATION_BACKEND=interface`。独立构建按[独立工程说明](../tests/standalone/README.md)选取四个模块，Windows 配置时另加 `-DCMAKE_TRY_COMPILE_CONFIGURATION=Release`。在各自独立构建目录执行 `<模块名>/<模块名>_benchmark`。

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

## 如何复核

按[独立构建与基准说明](../tests/standalone/README.md)准备本地依赖。在仓库根目录执行以下命令。下例只加载一个模块，替换 `m` 即可检查其他模块。

```sh
m=action
b="build/isolated/$m"
cmake -S tests/standalone -B "$b" -DMODULE="$m" -DCMAKE_BUILD_TYPE=Release
cmake --build "$b" -j2
ctest --test-dir "$b" --output-on-failure --no-tests=error
```

### 历史验证记录

旧版验证使用 Linux x86_64、GCC 14.2、Release。分别复制单个模块和独立示例工程，仅 Movement、Spatial 额外带入 `common/`。12 个模块均完成构建和基准运行，独立测试通过 33 项。启用 Jolt 的根工程原生回归通过 73 项，其中包含模块测试。另用 2,000 条实体记录重建不同格宽的 Spatial 索引，30 组精确范围查询结果一致。引擎端和 Web 端需分别以对应集成测试为准。


### 2026-12-12 模块重构复测

Linux x86_64，GCC 14.2，Xeon Platinum 8573C。独立工程使用 Release，根工程启用 Jolt 5.3，使用 `-O1 -DNDEBUG`。独立工程与根工程有重复用例，数量不相加。

- 逐个复制模块与独立工程，只有 Movement 和 Spatial 同时复制 `common/`。12 个示例、12 个基准均可分别运行。独立 CTest 通过 37 项，根工程 CTest 通过 78 项。
- Actor、Action、Movement、AI 的核心测试通过 AddressSanitizer 与 UndefinedBehaviorSanitizer。环境不支持 LeakSanitizer，本轮禁用泄漏检测。
- `assets_stress 10000 20` 验证 1 万个角色、41 万条流水、20 万次重试和 40 万次拒绝，检查了恢复后的资产守恒与幂等性。
- 按[场景压测](../games/nautilus/tests/scene_stress.cpp)运行 `64 16 1500 8 0 1`。1,024 名模拟玩家、6,464 个角色，验证 1,025,424 条移动确认和 2,048 次迁移。30 秒内完成 64,089 / 96,000 个计划实例步。忙碌实例跳过调度，耗时 P95 为 30.30 ms，未持续达到 50 Hz。
- WebRTC 测试覆盖 8 个实例、4 类场景、64 个客户端，全部收到输入确认且完成资产往返，期间无断连。
