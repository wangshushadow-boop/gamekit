# Nautilus 业务模块与接口

[设计总览](README.md) · [世界与玩法](game-design.md) · [配置校验与生效规则](configuration.md)

## 状态归属与依赖

下表按[玩法设计](game-design.md)划分职责，包含尚未实现的玩法。M01 至 M20 表示业务边界。依赖列列出所需的上游能力。每份状态只有一个写入方，其他模块通过查询、命令、事件或只读快照协作。涉及多方的变更由宿主统一提交。

### 世界与角色

| 模块 | 依赖 | 状态与规则 |
| --- | --- | --- |
| M01 世界目录 | 无 | 管理宇宙、星球、场景定义、挂载、星图坐标和全局编号。记录星球归属，产权规则由 M15 决定 |
| M02 场景 | M01 | 管理实例生命周期、分线、驻留、调度与交接。副本进度归 M13 |
| M03 玩家与角色 | M01 | 管理身份、角色所有关系、控制资格、基础数值、生命周期与重生。驻留归 M02，物品归 M06 |
| M04 运动 | M02、M03 | 处理运动意图、坐标约束、位姿提交和预测校正。伤害由 M05 裁决 |
| M05 动作与战斗 | M03、M04 | 判定动作准入、能力、状态效果、命中和伤害。通过角色接口提交数值变化 |
| M06 物品与装备 | M03 | 管理物品实例、容器、重量、快捷栏、仓储、穿脱和属性修正来源。货币归 M11 |

### 航行、探索与经营

| 模块 | 依赖 | 状态与规则 |
| --- | --- | --- |
| M07 飞船 | M02、M03、M04 | 管理船体、乘员、驾驶资格、停靠与航行意图。整船跨场景交接由 M02 协调 |
| M08 探索 | M02、M03、M06、M17 | 管理资源点、采集、刷新和发现记录。任务读取角色图鉴，不能重复写入发现记录 |
| M09 自由建设 | M02、M06、M15 | 管理地形修改、占地、构件支撑、建筑状态、设施授权与拆除。生产队列归 M10 |
| M10 工业 | M06、M09、M17 | 管理设施队列、供电、能耗、配送与离线结算。库存变更交给 M06 |
| M11 经济 | M06 | 管理钱包、报价、交易流水、订单、托管与委托履约。跨玩家结算由宿主统一提交 |
| M12 任务与对话 | M03、M06 | 管理任务轮次、对话选择、日常刷新、成就与奖励资格。货币奖励由宿主通过 M11 交付 |
| M13 副本挑战 | M02、M12、M14 | 管理准入、队伍快照、关卡进度、重置代次和完成记录。场景由 M02 提供 |

### 社会、生态与星系事件

| 模块 | 依赖 | 状态与规则 |
| --- | --- | --- |
| M14 社会关系 | M01、M03 | 管理公会、临时队伍、好友、屏蔽、外交、邮件投递与领取记录。队伍和公会身份独立 |
| M15 产权与保护 | M01、M14 | 判定产权变更、安全声明、宣战资格、据点争夺和报警条件。设施授权归 M09 |
| M16 文明 | M03、M10、M17 | 管理居民迁移、岗位、科技依赖与职业熟练度。根据已结算产出确定下一周期劳动力和解锁结果 |
| M17 环境 | M01 | 提供气候、昼夜、暴露和生存需求变化。角色与生产系统分别应用影响 |
| M18 非玩家角色 | M02、M04、M05、M17 | 处理感知、选敌和决策，按场景预算生成意图。警察也遵守战斗与阵营规则 |
| M19 世界事件 | M02、M05、M12、M14、M18 | 管理轮次、阶段、多人贡献、超时与结算资格。以权威结果计分，发奖交给宿主 |
| M20 行星工程 | M01、M02、M10、M15 | 计算推力、轨迹、冲突、合并与取消方案。目录变更、资产安置、角色迁移由宿主统一提交 |

## 与通用模块的关系

[通用模块](../../../modules/README.md)提供独立的状态管理与算法。Nautilus 负责玩法规则、时序和跨模块协调。下表是按职责划分的能力映射，包含设计中的玩法。

| 分类 | 通用能力 | 业务使用方 |
| --- | --- | --- |
| runtime | `actor`、`simulation`、`spawn`、`interest`、`significance`、`reservation` | M02 场景调度、M03 角色、M07 泊位、M18 NPC |
| motion | `spatial`、`movement`、`physics`（可选）、`navigation`、`vehicle` | M04 运动、M07 飞船、M18 导航 |
| behavior | `ai`、`perception_memory`、`interaction`、`dialogue` | M08 探索、M12 对话、M18 AI |
| battle | `ability`、`action`、`status_effect`、`combat` | M05 战斗、M18 行为、M19 贡献来源 |
| progression | `character`、`needs`、`profession`、`research` | M03 角色、M16 成长、M17 需求 |
| world | `weather`、`growth`、`terrain`、`environment`、`population` | M08 生态、M09 地形、M16 人口、M17 环境 |
| industry | `placement`、`production`、`construction`、`destruction`、`energy`、`logistics` | M09 建设、M10 工业、M20 行星能源 |
| items | `inventory`、`equipment`、`loot` | M06 库存、M08 采集、M12 奖励 |
| trade | `economy`、`market`、`contract` | M11 结算、订单与委托 |
| activities | `objective`、`quest`、`instance`、`world_event` | M08 图鉴、M12 任务、M13 挑战、M19 活动 |
| community | `organization`、`faction`、`reputation`、`territory`、`access_control`、`social`、`mail` | M09 设施权限、M14 社交、M15 产权 |

[组合事务](../../../modules/integration/README.md)通过公开接口协调多份状态。M06 使用 `gamekit::loadouts` 同步装备和属性，M11 与 M06 使用 `gamekit::trade` 同步货币和物品。场景生命周期由 M02 管理，通用挑战模块只管理队伍进度。

## 现有公共边界

| 使用方 | 可用入口 | 约束 |
| --- | --- | --- |
| 联机客户端 | [game.fbs](../network/game.fbs) 的 `Login`、`Command`、`WorldFrame`、`Motion`、`FrameAck` | 通过服务端会话发请求，输入必须与当前作用域匹配。迟到的资产请求只能查原回执。客户端不能提供权威余额、归属或奖励结果。 |
| 本地游戏与预测 | [nautilus_api.h](../include/nautilus/nautilus_api.h) 的 `nautilus_submit_input`、`nautilus_update`、`nautilus_get_snapshot`、`nautilus_motion_scene_actor_step` 等 | C ABI 使用现有结构与错误码。预测只提供本地反馈，真实接触、奖励和库存以权威结果为准。本地视图目前限制在地表。 |
| 服务端主循环 | [GameHost](../include/nautilus/game_host.hpp) 的 `connect_player`、`post_motion`、`dispatch_input`、`transact_asset`、`move_player`、`disconnect_player` | 使用当前 `InstanceBinding`。`move_player(binding, destination)` 和 `disconnect_player(binding)` 均复核完整绑定和场景写权限。取不到目标或交接失败时保留原绑定。 |
| 宿主与实例 | [SceneMessage](../include/nautilus/scene_message.hpp) 携带绑定、序号和按值封装的输入或资产命令。`asset::Request` 另外支持组织操作 | 一次请求只由一个拥有者派发。场景消息不能保存连接、网络缓冲或其他场景的引用。控制权变更、挂载和迁移只走宿主。 |
| 场景内系统 | [ActorSimulationPorts](../include/nautilus/ecs/systems/actor_simulation.hpp)、[ActorMotionPort](../include/nautilus/ecs/systems/motion_ports.hpp)、[ActorWorldQuery](../include/nautilus/ecs/world/world_query.hpp) | 查询、运动提交和权威效果分离。端口借用限当前步骤，持久记录只存编号和值。缺少运动提交端口时固定步拒绝执行。 |
| 持久化与恢复 | `GameHost::save / checkpoint / save_delta / restore` 与 [WorldStore](../server/world_store.hpp) | 完整保存要求宿主空闲。结构检查点允许保留忙碌实例上次已提交的数据。增量必须列全写入对象，禁止把增量单独当成可恢复的世界。 |

### 宿主的拒绝语义

| 请求 | 拒绝条件与结果 |
| --- | --- |
| `destination`、`move_player` | 目的地无效或交接失败时不返回新绑定。联机旅行遇到目标忙碌时返回 `NAUTILUS_QUEUE_FULL` |
| `disconnect_player`、`post_motion` | 绑定过期或当前实例忙碌时返回 `false`，保留当前控制权 |
| `dispatch_input`、`transact_asset` | 绑定过期或当前实例忙碌时返回 `NAUTILUS_DENIED`，不提交新回执 |
| `replay_asset` | 找不到与玩家、角色、原地址、序号及请求内容匹配的回执时返回 `NAUTILUS_STALE_REVISION` |

## 业务接口草案

以下伪签名描述模块间交换的数据和失败语义，尚未实现为统一的公共 API。查询返回只读值。`plan_*` 返回带目标编号和预期修订号的计划，不修改状态。宿主在提交前复核目标、权限、期限和修订号。`advance_*` 按指定时钟推进，同一步或同一事件只结算一次。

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

## 跨模块协作

**任务、挑战、事件。** M12 定义任务目标与奖励条件，M13、M19 使用条件快照。宿主把已确认的完成事实按来源、轮次和事实编号交回 M12。领奖键至少区分来源、轮次、受益人和奖励项。重连换会话后也要查同一领奖记录。网络序号只能去除请求重复，不能替代业务领奖键。

**市场、库存、邮件。** M11 生成付款计划，M06 校验交付。宿主同时提交款项、实物和回执。离线交付使用唯一交付编号，由 M14 记录待领取状态。领取时重新检查背包，不能同时走即时入包与邮件发放。跨玩家交易必须覆盖双方的资产和回执，单角色的写入范围只适用于个人交易。

**星球保护、战斗、警察。** M15 根据双方声明和目标性质返回决策。声明方的有主星球免受其他玩家攻击，声明方也不能攻击其他有主星球。宿主将同一决策用于攻击准入、实际伤害、建筑损坏和恶意撞击。合法入侵产生报警事实，宿主按配置延时和强度向 M18 派发任务。公共争夺区和设施访问权分别判定。

**购星与行星合并。** 多人竞购同一颗星球时只允许一人购得并扣款，普通购买保留买家的原有星球。M15 校验产权，M11 准备付款，M01 提供目录修订，M02 核对占用与迁移。合并另需 M20 提供新位置、保留星球、待迁移角色、设施、库存与未结任务清单。宿主暂停相关实例的新写入，等正在运行的任务交回结果后再复核计划。提交失败时保留双方的原星球和资产。不同所有者合并后的归属、补偿和安全声明冷却期尚未确定，规则缺失时拒绝相关操作。
