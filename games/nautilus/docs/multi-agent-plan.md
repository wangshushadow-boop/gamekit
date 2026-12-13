# 多 Agent 开发与统一验收

[架构审查](README.md) · [20 个模块和接口](business-modules.md)

## 调度原则

**每个业务模块指定一名负责人，主 Agent 统一集成。** M01 至 M20 是职责编号，G1 至 G10 是可验收的玩法。一个模块可在多个阶段继续补充，只有当前阶段需要的接口才进入开发。每批建议同时安排 2 至 3 个互不重叠的任务。人员不足时按表中顺序串行完成。

下表给出模块首次提供可用能力的顺序。前置模块已有可用实现时，先核对契约和回归用例，无需重写。尚未到接入阶段的模块可以用约定的值对象写用例，不能提前合入模拟数据或备用实现。

| 批次 | 首次交付的模块 | 开发内容 | 合并前必须看到的结果 |
| --- | --- | --- | --- |
| B0 | 主 Agent | 核对现有目标与用例，确定 G1 场景地址、绑定、资产比较字段和失败返回值 | 有可重复的启动数据、双方角色和一份失败用例清单 |
| B1 | M01 | 世界目录、可选目的地与地址校验 | 公开分线、私人星球入口和无效挂载可区分 |
| B2 | M02、M03 | 实例迁移与角色绑定并行核对 | 迁移失败保留源控制；新旧角色身份不混用 |
| B3 | M04、M06 | 运动确认、预测回放与角色资产快照 | 同一输入可回放，重连后物品实例及槽位对应 |
| B4 | M05 | 动作、命中、重生与旧输入拒绝 | G1 双人闭环成立，真实联机结果单列 |
| B5 | M11、M12、M14 | M02 先开放室内交互和存档入口，再并行接主城交易、任务对话、好友与队伍 | G2 同一室内场景中交易失败不扣款，任务和邀请可恢复 |
| B6 | M07、M17 | 登船与航行，环境采样并行准备 | G3 航行往返通过，M17 给出稳定的环境读数 |
| B7 | M08、M13 | 探索与副本挑战 | G4 同一资源不能重复采集，两队进度独立 |
| B8 | M15 | 产权与访问决策，接入 M11 的付款计划 | 同星竞购只有一份产权和一次成功扣款 |
| B9 | M09 | 地形修改、构件连接、占地、拆除与恢复 | G5 失败不扣料，成功重启后状态一致 |
| B10 | M10 | 能源、生产、配送与离线领取 | G6 接通订单和库存，整批提交守恒 |
| B11 | M18 | 扩展已有 NPC 行为，接入 M15 报警与 M05 战斗 | G7 保护声明双向有效，警力按规则生效 |
| B12 | M16 | 岗位、科研、职业和环境影响 | G8 同周期离线产出只记一次 |
| B13 | M19 | 多队贡献、阶段转换与结算 | G9 重连不重复计分，同一轮只产生一次终局 |
| B14 | M20 | 星球位移、碰撞预览和合并恢复 | G10 被保护星球不得被绕过，失败保留两星资产 |

顺序依据业务依赖和风险安排。产权提前到自由建设之前，环境先于采集与生产，队伍先于多人副本。已有 NPC、天气、建筑与生产在 G1 仍要通过回归。B11 扩展的内容是宇宙警察等新行为。

## 文件归属

下列路径相对 `games/nautilus/`。现有源文件指主要开发落点，配套的专用头文件和同名测试随任务分配。标为“拟新增”的路径仅在对应任务开始时创建。已存在系统能承担责任时直接沿用，避免并列实现。

| 负责人 | 可独立修改的范围 | 留给主 Agent 的接线 |
| --- | --- | --- |
| M01 | [目录](../include/nautilus/ecs/world/world_directory.hpp)、[世界规则](../rules/game_rules.cpp)、[宇宙配置](../config/world.yaml)、[实例布局](../config/activities.yaml) | 世界全局类型、公共编号和目录保存 |
| M02 | [实例管理](../src/scene/scene_manager.cpp)、[装配](../src/scene/scene_composer.cpp)、[非地表运行时](../ecs/world/cartesian_scene.cpp) | 宿主在线表、场景消息和客户端地址切换 |
| M03 | [角色域](../ecs/world/character_domain.cpp)、[生命周期](../ecs/systems/actor_lifecycle_system.cpp) | 控制权签发、跨场景迁移、通用角色快照字段 |
| M04 | [运动系统](../ecs/systems/movement_system.cpp)、[运动策略](../ecs/systems/motion_policy.cpp)、[预测](../ecs/world/actor_prediction.cpp) | 固定步顺序、运动协议与引擎回放 |
| M05 | [动作](../ecs/systems/action/)、[战斗](../ecs/systems/combat_system.cpp)、[能力](../ecs/systems/ability_system.cpp) | 全局阶段顺序、跨系统效果与动作回执 |
| M06 | [库存](../ecs/systems/inventory_system.cpp)、[玩家资产](../ecs/systems/player_assets.cpp)、[仓库](../ecs/systems/warehouse.cpp)、[快捷栏](../ecs/systems/quickslots.cpp) | 交易和生产回调、全局资产流水 |
| M07 | 拟新增 `ecs/systems/vehicle_system.cpp`，扩展 `config/motion.yaml` | 驾驶控制、跨实例迁移、客户端操控协议 |
| M08 | [生态](../ecs/systems/ecology.cpp)，拟从 `home.cpp` 提取采集逻辑至 `ecs/systems/gathering.cpp` | 交互路由、资源移除与库存提交 |
| M09 | [建筑](../ecs/systems/construction_system.cpp)、[建筑展示数据](../ecs/systems/home_view.cpp)，拟新增 `ecs/systems/terrain_edit.cpp` | 地表重建、物理刷新、存档字段 |
| M10 | [设施生产](../ecs/systems/facility_system.cpp)，拟新增 `ecs/systems/power_grid.cpp` | 建筑目录、仓库提交和离线加载 |
| M11 | [经济](../ecs/systems/economy_system.cpp)、[商店模板](../config/trade.yaml) | 多方资产事务、购星付款与回执 |
| M12 | [任务系统](../ecs/systems/quest_system.cpp)、[探索任务](../config/definitions/quests/quests.yaml)和[掉落表](../config/definitions/loot/loot.yaml) | 发现、对话、挑战完成和奖励提交 |
| M13 | 拟新增 `src/challenge.cpp`，扩展 `config/activities.yaml` | 目标准入、场景实例与挑战记录关联 |
| M14 | [组织规则](../include/nautilus/rules/organizations.hpp)，拟新增 `src/society.cpp` | 组织快照发布、角色身份验证和附件事务 |
| M15 | 拟新增 `rules/planet_access.cpp`，从 M01 消费目录只读事实 | 产权、声明和操作权限统一提交 |
| M16 | 拟新增 `ecs/systems/settlement.cpp`，扩展 `config/industry.yaml` | 岗位与生产的周期边界、研究投入 |
| M17 | [天气](../src/weather.cpp)、[环境系统](../include/nautilus/ecs/systems/environment_system.hpp)、[气候模板](../config/definitions/planets/climates.yaml) | 时间来源、离线补算与角色资源提交 |
| M18 | [NPC 系统](../ecs/systems/npc_system.cpp)、[AI 模板](../config/behavior.yaml) | 警察派遣、生成时机与场景命令 |
| M19 | 拟新增 `src/world_event.cpp`，扩展 `config/activities.yaml` | 统一时钟、贡献事实与奖励回执 |
| M20 | 拟新增 `rules/planet_engineering.cpp` | 世界目录变更、实例冻结、角色安置与恢复 |

### 共享文件由主 Agent 串行维护

- **装配和测试注册**包括 [CMakeLists.txt](../CMakeLists.txt)、[sources.cmake](../sources.cmake)、[场景测试数据](../tests/scenario.cmake)。每个子任务提交独立测试文件名、依赖目标和运行参数，主 Agent 统一注册。
- **全局身份和调度**包括 [GameHost 各实现文件](../src/host/)、[场景运行时](../include/nautilus/ecs/world/scene_runtime.hpp)、[场景类型](../include/nautilus/scene_types.hpp)、[地表组合](../ecs/world/surface_scene.cpp)、[驻留接口](../ecs/world/surface_residents.cpp)、[角色固定步](../ecs/systems/actor_simulation.cpp)及其共享头文件。
- **共享业务文件**包括 [home.cpp](../ecs/systems/home.cpp)、[WorldSystem](../include/nautilus/ecs/systems/world_system.hpp)、[家园目录](../rules/home_catalog.cpp)、[家园配方](../config/definitions/recipes/recipes.yaml)、[world.yaml](../config/world.yaml)。例如 M08 新建采集实现后，由主 Agent 在同一批内移除原实现、修改调用方并核对符号唯一。
- **接口和持久化**包括 [C ABI](../include/nautilus/nautilus_api.h)、[API 实现](../src/nautilus_api.cpp)、[消息分发](../src/scene/scene_message.cpp)、[协议](../network/game.fbs)、[联机宿主](../server/server_host.cpp)、[世界保存](../src/persistence/world_save.cpp)、[场景保存](../src/persistence/save.cpp)和 [SQLite](../server/world_store.cpp)。新协议还要同步核对两个引擎的请求与投影。
- 子任务确需改共享文件时，先写出所需字段、接口、错误结果与测试，由主 Agent 先提交契约或在指定时间将单个文件交给唯一负责人。同批不让两个 Agent 改同一文件。不得依靠合并时任选一份实现解决状态所有权冲突。

## G1 双人往返验收

B0 至 B4 由主 Agent 统一验收，M01 至 M06 各由一名 Agent 负责。[集成记录](g1.md)列出固定数据、真实接口和运行结果。下表中的 S 是两人会合的地表，T 是太空实例。

| 步骤 | 执行与检查 | 可复用用例 |
| --- | --- | --- |
| 1 | M01 检查自动选线与显式选线。两人会合，错误宇宙、非法实例和同时指定两种入口均失败 | [宇宙](../tests/universe_test.cpp)、[实例](../tests/instance_test.cpp) |
| 2 | M02 让 T 忙碌，要求 A 前往 T。核对 S 中的原会话仍能移动，B 不受影响。M03 单独核对断线释放与重新取得角色控制 | [并行调度](../tests/scene_parallel_test.cpp)、[实体归属](../tests/scene_ownership_test.cpp)、[多人地表](../tests/local_players_test.cpp) |
| 3 | M04 回放一段固定输入，记录移动确认。M06 执行一次换装与失败的背包操作，记录物品实例、槽位和版本 | [运动策略](../tests/motion_policy_test.cpp)、[角色模拟](../tests/actor_simulation_test.cpp)、[库存修订](../tests/inventory_revision_test.cpp) |
| 4 | M05 在地表完成一次可验证的动作或对 NPC 的命中。记录结算后的状态作为旅行基线。A 进入 T，旧作用域的动作不生效，旧资产请求最多重放原回执 | [动作](../tests/action_test.cpp)、[战斗反馈](../tests/combat_feedback_test.cpp)、[场景消息](../tests/scene_messages_test.cpp) |
| 5 | 主 Agent 让 A 在 T 断线并重新登录，随后回到 S，再重启服务端。核对 A、B 不串号，地址符合配置，旅行前后的资产无意外变化。验证旧输入不能控制新会话 | [场景存储](../tests/scene_store_test.cpp)、[联机会话](../tests/lan_test.py)、[跨端验证](../tests/cross_client_test.py) |

[character_checks.hpp](../tests/character_checks.hpp) 的 `same_assets` 已比较实体、背包格位、装备实例和快捷栏。[lan_test.py](../tests/lan_test.py) 的 `instance_travel` 已覆盖分线会合与非地表位姿恢复，`asset_travel` 已覆盖旧地址重放。新增的 `travel_roundtrip` 在同一次旅程中检查动作和资产。默认断线策略为 `despawn`，重登时优先选择有效的上次地址，不能把断线期间实体暂时离场当成角色被删除。

[宿主往返测试](../tests/travel_roundtrip_test.cpp)在原生环境使用完整快照。Linux 检测到 SQLite 时增跑 `nautilus.travel_sqlite`，先检查增量，再关闭宿主和数据库重新打开。

## G1 至 G10 的玩家验收

按[开发路线](../../../docs/roadmap.md)顺序交付。每项都在实际玩法接入时做组合验证，完成当前项后再扩大范围。

| 阶段 | 主责与配合 | 通过标准 |
| --- | --- | --- |
| G1 多人动作与场景 | M01 至 M06 | 上述双人往返、忙碌拒绝、迟到请求和重启恢复均通过 |
| G2 黑洞主城 | M02、M11、M12、M14，配合 M06 | 在主城会合，使用市场、任务大厅、赌场和室内入口。测试每日任务只接取一次、商店失败不扣款、赌场结算重试不重复扣付 |
| G3 飞船与航行 | M07，配合 M02、M03、M04 | 从室内登船、交接驾驶、离开地表、停靠和返航。抢座只有一个成功者，交接失败可由原驾驶员继续控制 |
| G4 探索与副本 | M08、M13，配合 M06、M12、M14、M17 | 无主星采集后组队挑战、回城交任务。双队进度隔离，过期挑战指令无效，成就与奖励仅结算一次 |
| G5 购星与建设 | M15、M09，配合 M01、M06、M11 | 同星竞购、挖水库、堆山、建设住宅与工厂。重进复查地形与产权，失败不扣料，重复拆除不重复回收 |
| G6 工业与贸易 | M10、M11，配合 M06、M09、M14 | 生产、配送、交易与离线交付闭环。缺电、撤单、部分成交及满仓后，库存、托管资产、余额和回执可核对 |
| G7 星球保护与攻防 | M15、M18，配合 M05、M07、M09、M14 | 安全声明双向生效。公开据点唯一归属，私人仓库授权独立。覆盖太空遭遇、地表攻防和延时警察支援 |
| G8 公会与文明 | M14、M16，配合 M10、M17 | 外交、共同建设、居民就业、职业和科技生效。缺工缺料限制产出，重复恢复同一离线区间不增发 |
| G9 宇宙 Boss | M19，配合 M05、M12、M14、M18 | 多队参加同一事件，贡献按权威事实去重，超时与击败竞态仅结算一次。单独记录同场负载 |
| G10 行星工程 | M20，配合 M01、M02、M09、M10、M15 | 预览轨迹和受影响资产，再提交位移或合并。保护声明不能被碰撞绕过，失败保留原两星，成功只有一个有效归属 |

## 交付、合并和复测

1. **派工**。主 Agent 给出阶段、负责编号、允许写入文件、上游接口及版本、输入输出、不得改变的状态和本批失败用例。其他文件只读。
2. **独立实现**。每个 Agent 先给出正常、边界、失败测试，再实现最小职责。涉及状态时补捕获、恢复与重复操作。交付变更文件、配置与单位、测试命令、实际结果、待接线项。未接通的功能标注为待集成。
3. **统一接线**。主 Agent 按依赖顺序装配，检查命令解码、规则复核、唯一写入者、回执、存档和投影。每合并一个模块先跑定向测试，每批结束跑原生回归。失败时保留已通过的上游结果，暂停受影响的下游接入。
4. **最终验收**。使用同一存档完成主城组队、航行、探索、任务、购星、建厂、交易，再重启复查。另用独立存档注入支付失败、重复领奖、掉线、超时和合并中断。没有真实客户端结果的阶段保留“待联机验收”状态。

### 本地命令与审查基线

在仓库根目录执行。先查看用例清单，再核对实际结果。可选目标未被构建时，仅凭 CTest 返回成功不足以证明这些用例已运行。

```sh
cmake --preset dev
cmake --build --preset dev
ctest --preset dev -N -R '^nautilus[.]'
ctest --preset dev -R '^nautilus[.]' --no-tests=error --output-on-failure
```

B0 审查基线为 WSL dev 29/29、Windows Release 32/32。集成后的结果与命令见 [G1 验收](g1.md)。

启用物理后端并具备 FlatBuffers、LibDataChannel、SQLite 等依赖后，按[构建条件](../CMakeLists.txt)核对 `nautilus.scene_density`、`nautilus.scene_messages`、`nautilus.scene_store`、`nautilus.planet_physics` 和 `nautilus.jolt_platform` 五项均已注册并通过。再准备真实姿态数据和客户端，使用同一版本的服务端与数据目录。

```sh
# 下列变量由验收环境指定，指向已构建的程序、数据和客户端目录。
python3 games/nautilus/tests/lan_test.py "$SERVER" "$DATA" "$POSES"
python3 games/nautilus/tests/cross_client_test.py "$SERVER" "$DATA" "$POSES" "$GODOT" "$PROJECT" "$SITE" "$NODE_DEPS"
```

WebRTC 回环测试与 Godot、Chromium 跨端测试分别记录。用 `lan_test.py "$SERVER" "$DATA" "$POSES" --roundtrip` 可单独复测 G1。
