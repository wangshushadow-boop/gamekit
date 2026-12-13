# 业务模块、依赖与公共接口

[代码审查与架构](README.md) · [开发顺序与验收](multi-agent-plan.md)

## 如何使用这份表

- **现有入口**列出可从源码核对的符号。它们有不同的访问级别，内部方法只能由现有拥有者调用。**拟议接口**是模块之间的最小协作约定，尚未实现。下文使用伪签名，实际编码时优先复用已有类型和函数。
- M01 至 M20 是业务职责编号。表中的“依赖”表示某项业务需要的上游能力，按编号查询对应行。主 Agent 从上游提取只读事实或端口，按顺序调用。依赖关系不授予访问对方可写对象的权限。
- “负责”表示有权决定和提交该类状态的业务职责。现有存储可能仍在同一个 `CharacterDomain`、`WorldDirectory` 或 `WorldSystem` 中。拆分时保留原存储，避免两份可写真相。
- 编号表中的“已有”指当前覆盖部分业务，仍需按场景验收。“规划”表示尚未发现完整的 Nautilus 业务实现。已有同名通用模块并不等于已经接入游戏。

## 现有公共边界

| 使用方 | 可用入口 | 约束 |
| --- | --- | --- |
| 联机客户端 | [game.fbs](../network/game.fbs) 的 `Login`、`Command`、`WorldFrame`、`Motion`、`FrameAck` | 通过服务端会话发请求，输入必须与当前作用域匹配。迟到的资产请求只能查原回执。客户端不能提供权威余额、归属或奖励结果。 |
| 本地游戏与预测 | [nautilus_api.h](../include/nautilus/nautilus_api.h) 的 `nautilus_submit_input`、`nautilus_update`、`nautilus_get_snapshot`、`nautilus_motion_scene_actor_step` 等 | C ABI 使用现有结构与错误码。预测只提供本地反馈，真实接触、奖励和库存以权威结果为准。本地视图目前限制在地表。 |
| 服务端主循环 | [GameHost](../include/nautilus/game_host.hpp) 的 `connect_player`、`post_motion`、`dispatch_input`、`transact_asset`、`move_player`、`disconnect_player` | 使用当前 `InstanceBinding`。`move_player(binding, destination)` 和 `disconnect_player(binding)` 均复核完整绑定和场景写权限。取不到目标或交接失败时保留原绑定。 |
| 宿主与实例 | [SceneMessage](../include/nautilus/scene_message.hpp) 携带绑定、序号和按值封装的输入或资产命令。`asset::Request` 另外支持组织操作 | 一次请求只由一个拥有者派发。场景消息不能保存连接、网络缓冲或其他场景的引用。控制权变更、挂载和迁移只走宿主。 |
| 场景内系统 | [ActorSimulationPorts](../include/nautilus/ecs/systems/actor_simulation.hpp)、[ActorMotionPort](../include/nautilus/ecs/systems/motion_ports.hpp)、[ActorWorldQuery](../include/nautilus/ecs/world/world_query.hpp) | 查询、运动提交和权威效果分离。端口借用限当前步骤，持久记录只存编号和值。缺少运动提交端口时固定步拒绝执行。 |
| 持久化与恢复 | `GameHost::save / checkpoint / save_delta / restore` 与 [WorldStore](../server/world_store.hpp) | 完整保存要求宿主空闲。结构检查点允许保留忙碌实例上次已提交的数据。增量必须列全写入对象，禁止把增量单独当成可恢复的世界。 |

G1 的实际调用位置、错误结果与回归入口见[集成记录](g1.md)。下文的提议接口继续用于规划后续玩法。

## 与通用模块目录对照

下表按 [modules 的 11 个基础分类](../../../modules/README.md)列出 51 个模块。截至审查基线，Nautilus 的 [CMake 装配](../CMakeLists.txt)与业务源码涉及 28 个常规基础模块和 1 个可选物理模块。其余 22 个是后续按需评估的能力。接入目标代表存在代码依赖，不能据此判定整项玩法已经完成。

| 分类 | 当前依赖 | 后续按需接入 | 主要业务使用方 |
| --- | --- | --- | --- |
| runtime | `actor`、`simulation`、`spawn`、`interest`、`significance` | `reservation` | M02 场景调度、M03 角色、M07 泊位、M18 NPC |
| motion | `spatial`、`movement`、`physics`（可选） | `navigation`、`vehicle` | M04 运动、M07 飞船、M18 导航 |
| behavior | `ai`、`perception_memory`、`interaction` | `dialogue` | M08 探索、M12 对话、M18 AI |
| battle | `ability`、`action`、`status_effect`、`combat` | 无 | M05 战斗、M18 行为、M19 贡献来源 |
| progression | `character` | `needs`、`profession`、`research` | M03 角色、M16 成长、M17 需求 |
| world | `weather`、`growth` | `terrain`、`environment`、`population` | M08 生态、M09 地形、M16 人口、M17 环境 |
| industry | `placement`、`production` | `construction`、`destruction`、`energy`、`logistics` | M09 建设、M10 工业、M20 行星能源 |
| items | `inventory`、`equipment` | `loot` | M06 库存、M08 采集、M12 奖励 |
| trade | `economy` | `market`、`contract` | M11 结算、订单与委托 |
| activities | `objective` | `quest`、`instance`、`world_event` | M08 图鉴、M12 任务、M13 挑战、M19 活动 |
| community | `organization`、`faction`、`reputation`、`territory`、`access_control` | `social`、`mail` | M09 设施权限、M14 社交、M15 产权 |

两项[组合事务](../../../modules/integration/README.md)另计。M06 使用 `gamekit::loadouts` 协调装备和属性，M11 与 M06 使用 `gamekit::trade` 协调货币和物品。游戏中的 `ConstructionSystem` 已有设施摆放逻辑，仍未接入同名通用构件模块。M01 的宇宙目录和 M02 的场景生命周期继续由游戏管理，不能用 M13 的通用挑战模块替代。

## 模块职责与依赖

### 世界和角色基础

| 编号与职责 | 依赖 | 负责及边界 | 现有入口与接入缺口 |
| --- | --- | --- | --- |
| M01 World 世界目录 | 无 | 宇宙、星球、场景定义、挂载关系、星图坐标和全局编号。产权判定归 M15 | 已有 [WorldDirectory](../include/nautilus/ecs/world/world_directory.hpp)、[GameRules::populate](../rules/game_rules.cpp)。需要补主城标识、星际入口和安全区配置 |
| M02 Scene 场景 | M01 | 活动实例、驻留、分线、休眠、任务调度和交接。副本进度归 M13 | 已有 [SceneManager::transfer](../src/scene/scene_manager.cpp) 与 [SceneComposer::compose](../src/scene/scene_composer.cpp)。需要补目的落点、整组迁移与准入复核 |
| M03 Player 玩家与角色 | M01 | 玩家身份、角色所有关系、控制资格、基础数值、生命周期与重生。位置由 M02 管理，物品归 M06 | 已有 [CharacterDomain](../ecs/world/character_domain.cpp)、[ActorLifecycleSystem::respawn](../ecs/systems/actor_lifecycle_system.cpp)。[会话](../src/host/session.cpp)在取得控制后签发新代次，重启时延续存档中的水位 |
| M04 Movement 运动 | M02、M03 | 运动意图、位姿提交、地表与局部坐标约束、预测校正。不得裁决伤害 | 已有 [MovementSystem](../ecs/systems/movement_system.cpp)、[运动预测](../ecs/world/actor_prediction.cpp)。非地表运动仍在 CartesianScene 内，需按载具和室内需求扩展 |
| M05 Combat 动作与战斗 | M03、M04 | 动作准入、能力、状态效果、命中和伤害计划。经角色端口提交数值变化，奖励由其他模块结算 | 已有 [ActionSystem](../ecs/systems/action_system.cpp)、[CombatSystem](../ecs/systems/combat_system.cpp)、[地表执行器](../src/surface/combat_executor.cpp)。太空和室内尚缺相应执行与投影 |
| M06 Inventory 物品与装备 | M03 | 物品实例、容器、重量、快捷栏、仓储、穿脱与属性修正来源。货币归 M11 | 已有 [InventorySystem](../ecs/systems/inventory_system.cpp)、[PlayerAssetsSystem](../ecs/systems/player_assets.cpp)、[仓库](../ecs/systems/warehouse.cpp)。多物品交付需按批次预检，失败不部分入包 |

### 航行、探索和经营

| 编号与职责 | 依赖 | 负责及边界 | 现有入口与接入缺口 |
| --- | --- | --- | --- |
| M07 Vehicle 飞船 | M02、M03、M04 | 船体、乘员、驾驶资格、停靠和航行意图。跨实例交接交给 M02 | 规划。可用 [Vehicle](../../../modules/motion/vehicle/README.md) 处理座位。跨船互斥、失联交接和飞行规则需由游戏实现 |
| M08 Exploration 探索 | M02、M03、M06、M17 | 资源点、采集结果、发现事实与刷新。图鉴沿用角色记录，奖励消费方不重复写图鉴 | 已有 [WorldSystem::collect_resource](../ecs/systems/home.cpp)、[生态更新](../ecs/systems/ecology.cpp)和 [CharacterState::collection](../include/nautilus/ecs/components/character.hpp)。需补星际资源与可追踪的发现事实 |
| M09 Construction 自由建设 | M02、M06、M15 | 地形修改、占地、构件支撑、建筑状态、设施访问控制及拆除。生产队列归 M10 | 已有 [ConstructionSystem](../ecs/systems/construction_system.cpp)、[地形采样](../src/planet.cpp)。需接入局部挖填、构件吸附、失效和碰撞更新 |
| M10 Industry 工业 | M06、M09、M17 | 设施队列、供电、能耗、配送和离线结算。库存提交归 M06 | 已有 [WorldSystem::facility_action](../ecs/systems/facility_system.cpp)和[设施配置](../templates/home/catalog.yaml)。需扩展配方、电网、在途货物与取消规则 |
| M11 Economy 经济 | M06 | 钱包、价格、交易流水、订单和委托履约。跨玩家结算由宿主统一提交 | 已有 [EconomySystem::trade_actor](../ecs/systems/economy_system.cpp)与[商店](../templates/economy/shop.yaml)。需补主城交易、订单托管、税费及付款计划 |
| M12 Quest 任务与对话 | M03、M06 | 任务轮次、对话选择、日常刷新、成就和奖励资格。货币交付由宿主调用 M11 | 规划。已有图鉴进度可复用，[Quest](../../../modules/activities/quest/README.md) 管理任务状态，[Dialogue](../../../modules/behavior/dialogue/README.md) 计算分支。需补持久任务日志与每轮唯一领奖记录 |
| M13 Instance 副本挑战 | M02、M12、M14 | 挑战准入、队伍快照、关卡进度、重置代次和完成事实。场景实例由 M02 提供 | 已有 [dungeon 场景种类](../include/nautilus/scene_types.hpp)，挑战逻辑规划中。[Instance](../../../modules/activities/instance/README.md) 可管理单队进度，仍需绑定场景和奖励记录 |

### 社会、生态与星系事件

| 编号与职责 | 依赖 | 负责及边界 | 现有入口与接入缺口 |
| --- | --- | --- | --- |
| M14 Society 社会关系 | M01、M03 | 公会、临时队伍、好友、屏蔽、外交、邮件投递与领取记录。附件通过宿主交付 | 已有 [GameHost::organization_action](../src/host/commands.cpp) 和[组织规则](../include/nautilus/rules/organizations.hpp)。当前组织不开放解散和移交。临时队伍需独立实例，不能覆盖公会身份 |
| M15 Territory 产权与保护 | M01、M14 | 产权变更规则、安全声明、宣战资格、公共据点争夺和报警条件。星球关系由 M01 存储，设施 ACL 由 M09 保存 | 已有 [认领、放弃与转让](../rules/game_rules.cpp)。购买结算、双向免战、警力和延迟响应待接入 |
| M16 Civilization 文明 | M03、M10、M17 | 居民迁移、岗位、科技依赖与职业熟练度。以已结算产出为输入，提供下一周期可用劳动力和解锁结果 | 规划。可复用 [Population](../../../modules/world/population/README.md)、[Research](../../../modules/progression/research/README.md)、[Profession](../../../modules/progression/profession/README.md) |
| M17 Environment 环境 | M01 | 气候、昼夜、暴露与生存需求变化。只提供环境读数与影响计划，不直接改角色资源或生产账 | 已有 [EnvironmentSystem](../include/nautilus/ecs/systems/environment_system.hpp)、[天气采样](../src/weather.cpp)。持续暴露、个人需求与离线影响待接入 |
| M18 AI 非玩家角色 | M02、M04、M05、M17 | 感知、目标、决策与意图。决策遵循场景预算，警察不能绕过战斗和阵营规则 | 已有 [NpcSystem](../ecs/systems/npc_system.cpp)与[行为模板](../templates/ai/)。主城服务角色、警察和 Boss 行为待补 |
| M19 WorldEvent 世界事件 | M02、M05、M12、M14、M18 | 事件轮次、阶段、多人贡献、超时和结算资格。使用权威战斗结果，发奖交给宿主 | 规划。复用 [WorldEvent](../../../modules/activities/world_event/README.md)。首次按单一活动实例接入，跨场景贡献需独立去重 |
| M20 PlanetEngineering 行星工程 | M01、M02、M10、M15 | 引擎推力、轨迹、冲突预测、合并计划和取消。目录、资产及角色迁移由宿主统一提交 | 已有 `GameHost::place_planet` 进行位置登记。持续运动、碰撞、合并、安置和失败恢复均待设计实现 |

## 拟议接口清单

以下是**待实现的业务接口草案**，每项只列首个需要稳定的调用边界。参数名表示所需事实，不规定新增同名 C++ 类型。无需给每个业务模块新增 C ABI 或网络操作码。

查询返回只读值。`plan_*` 返回不产生副作用的计划，带目标编号和预期修订号。宿主在提交前复核目标、权限、期限和修订号，失败时返回明确原因。`advance_*` 由拥有者按指定时钟推进，重复输入同一步或同一业务事件不得重复结算。已有入口满足需求时直接使用，在评审记录中标注对应关系。

| 编号 | 输入与结果 | 拒绝或重试条件 |
| --- | --- | --- |
| M01 | `resolve_destination(origin, planet_or_instance, player) → address` | 星球与实例入口互斥，地址无效或目标不可选时拒绝 |
| M02 | `plan_transfer(bindings, destination, arrival, admission) → transfer_plan` | 先核对所有乘员，任一目标忙或绑定过期则保留整组原驻留 |
| M03 | `control_view(player, character) → binding, life_state` | 无控制资格不发放可操作绑定，重连不得新建重复角色 |
| M04 | `submit_motion(actor, step, collision_facts) → motion_feedback` | 位置和空间索引同步提交，非法位姿保持原状 |
| M05 | `resolve_action(actor, intent, target_facts, permission) → effects` | 权限或目标失效不得造成伤害，预测不能提交权威效果 |
| M06 | `plan_items(owner, changes, expected_revision) → inventory_plan` | 缺料、超重、满格或版本冲突整批失败 |
| M07 | `plan_board(ship, seat, character, eligibility) → occupancy_plan` | 最后一个座位只允许一次成功，失败不释放原座 |
| M08 | `plan_gather(actor, node, tick) → yield_plan, discovery` | 资源已耗尽或入包失败不推进发现与采集冷却 |
| M09 | `plan_build(actor, site, parts, terrain_revision, permission) → footprint, cost` | 地形变化、占地冲突或支撑失效不扣料 |
| M10 | `plan_job(facility, operation, job_revision, now_ms) → queue_change, items` | 满仓保留可领状态，已领取的任务不能再次交付 |
| M11 | `plan_payment(payer, payee, amount, quote_revision) → payment_plan` | 金额、报价或余额校验失败不改变任何钱包 |
| M12 | `apply_fact(character, objective, fact_id, amount) → progress, entitlement` | 同一事实只计一次。完成与领取分开记录，领取失败保留资格 |
| M13 | `advance_challenge(run_id, generation, party, fact_id) → stage, completion` | 拒绝旧代次、其他队伍或已处理的关卡事实 |
| M14 | `membership_view(player) → party, guild, revision` | 使用时复核快照版本。退出队伍不改变公会 |
| M15 | `evaluate_access(subject, target, action, ownership, declarations, now) → decision, reason` | 所有权或声明变化后重新判定，默认拒绝未定义的攻防操作 |
| M16 | `advance_settlement(settlement, period, jobs, output, climate) → assignments, unlocks` | 同周期不重复发放收益，岗位总数不得超过可就业人口 |
| M17 | `sample_environment(planet, position, interval) → exposure, modifiers` | 时间区间倒置拒绝，零时长无累计影响 |
| M18 | `choose_intent(npc, observations, assignment, tick) → intent` | 目标失效则重新查询或待机。意图不保证动作一定获准 |
| M19 | `record_contribution(event_id, round, fact_id, participant, value) → credit` | 只接受有效轮次的权威事实。重复、迟到或终局后的贡献不计入 |
| M20 | `plan_merge(planets, trajectories, permissions, revisions) → relocation_plan` | 任一保护限制、归属冲突、未安置资产或版本变化都阻止提交 |

## 避免循环依赖的四个协作流程

**任务、挑战、事件。** M12 定义任务目标与奖励条件，M13、M19 使用条件快照。宿主把已确认的完成事实按来源、轮次和事实编号交回 M12。领奖键至少区分来源、轮次、受益人和奖励项。重连换会话后也要查同一领奖记录。网络序号只能去除请求重复，不能替代业务领奖键。

**市场、库存、邮件。** M11 生成付款计划，M06 校验交付。宿主同时提交款项、实物和回执。离线交付使用唯一交付编号，由 M14 记录待领取状态。领取时重新检查背包，不能同时走即时入包与邮件发放。现有单角色商店回调不能直接保证跨场景、跨玩家原子性。

**星球保护、战斗、警察。** M15 根据双方声明和目标性质返回决策。声明方的有主星球免受其他玩家攻击，声明方也不能攻击其他有主星球。主 Agent 将同一决策用于攻击准入、实际伤害、建筑损坏和恶意撞击。合法入侵产生报警事实，宿主按配置延时和强度向 M18 派发任务。公共争夺区和设施访问权分别判定。

**购星与行星合并。** M15 校验产权，M11 准备付款，M01 提供目录修订，M02 核对占用与迁移。合并另需 M20 提供新位置、保留星球、待迁移角色、设施、库存与未结任务清单。先冻结相关实例的新写入并等在途任务交回，再复核计划。跨域提交和恢复未验证前只做预览。不同所有者合并后的归属、补偿和安全声明冷却期属于待定玩法，未定时拒绝相关操作。
