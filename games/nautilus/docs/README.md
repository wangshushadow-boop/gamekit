# Nautilus 业务架构与代码审查

2026-12-13 在原始审查基线 `2b3a5c2` 上完成 G1 业务集成。本文记录当前代码、接入风险和业务边界。后续按[业务模块与接口](business-modules.md)分工，按[多 Agent 开发计划](multi-agent-plan.md)合并与验收。

**[G1 双人跨场景往返](g1.md)已接通。** 两名玩家在同一地表会合并完成一次动作交互，一人进入太空，另一人留在地表。旅行者断线重连并返回，核对两人的角色、装备、钱包和控制权。下一项是 G2 黑洞主城。

## 设计范围

首期以一个星系为内容范围。中心的被动黑洞承载安全主城、市场、娱乐与任务服务。外围有公共资源星、可争夺建设区和私人星球。玩家可以徒步或驾驶飞船旅行，参与副本和世界事件，经营产业，决定是否参与星球攻防，后期再开展行星迁移和合并。现有目录允许多个宇宙，首期配置无需删减地址中的宇宙编号。

业务分成 20 项职责。保留现有 C++20 宿主、场景和 ECS，按玩法增量拆开共享文件。模块编号用于分工，不要求创建 20 个库、管理器、线程或服务。基础算法由 [modules](../../../modules/README.md) 提供，换装、交易可复用[事务库](../../../modules/integration/README.md)。业务层定义权限、时序、收益和持久化。输入设备、画面、界面及平台存储归 [engines](../../../engines/README.md)。

[游戏对象配置](configuration.md)记录 E0–E7 的定义目录、继承规则、行为与星球组合、调参边界和存档语义。服务端规则与客户端表现各自加载，通用模块按业务传入的数据工作。

## 现有调用关系

```mermaid
flowchart TD
    Client["联机客户端"] --> Wire["WebRTC / FlatBuffers"]
    Wire --> Session["PlayerSession 与服务端主循环"]
    Session --> Host["GameHost"]
    Local["本地游戏 C ABI"] --> Host
    Host --> Directory["WorldDirectory 与世界实体归属"]
    Host --> Manager["SceneManager"]
    Manager --> Composer["SceneComposer"]
    Composer --> Surface["SurfaceScene 地表"]
    Composer --> Cartesian["CartesianScene 太空 / 室内 / 副本"]
    Surface --> Domain["各实例独立的 CharacterDomain"]
    Cartesian --> Domain
    Surface --> Actors["ActorWorld 与 ActorSimulation"]
    Session --> Store["WorldStore 写队列与 SQLite"]
    Host --> Snap["完整快照与增量"]
    Snap --> Store
    Store -. 按影响范围确认 .-> Session
    Session --> Projection["实例投影与兴趣筛选"]
    Projection --> Client
```

图中箭头表示调用或数据流。两种运行时各自持有角色域，未驻留角色另由宿主保管。服务端直接调用 C++ 宿主。本地 C ABI 和客户端运动预测也有自己的入口，不能把本地调用成功当成联机命令已接通。

| 位置 | 当前实现与约束 |
| --- | --- |
| [源文件清单](../sources.cmake)与[构建入口](../CMakeLists.txt) | 原生业务主要由 `nautilus_core` 提供，`nautilus_api` 暴露 C 接口。物理后端、服务端和网络测试受构建条件控制。 |
| [GameHost](../include/nautilus/game_host.hpp) 与 [WorldDirectory](../include/nautilus/ecs/world/world_directory.hpp) | 分别保存活动绑定和持久关系。星球、场景定义、实例、角色各有编号。角色所有者、当前控制者、实体驻留地、家园和星球所有权分别维护。 |
| [SceneManager](../src/scene/scene_manager.cpp) 与 [SceneRuntime](../include/nautilus/ecs/world/scene_runtime.hpp) | 宿主激活实例、调度工作任务、收回结果。不同实例可并行，`pending_` 阻止同一实例重复调度。忙碌实例跳过本轮，其他实例继续推进。 |
| [地表装配](../ecs/world/surface_scene.cpp) 与 [角色模拟](../ecs/systems/actor_simulation.cpp) | 地表更新时间、收集 NPC 意图、装配运动与效果端口。角色先处理输入和换装，再刷新碰撞、统一移动、结算命中并收尾。固定步期间禁止增删角色行。 |
| [角色域](../include/nautilus/ecs/world/character_domain.hpp) 与 [角色快照](../ecs/world/character_domain.cpp) | 域内持有角色数值、库存和经济系统。角色旅行携带角色数据，设施、商店与生态留在原地。宿主提供物品发号序列。 |
| [联机会话](../server/player_session.cpp)、[宿主循环](../server/server_host.cpp) 与 [实例发布](../server/instance_connections.cpp) | 校验会话、区分连续输入与可靠请求，收回场景写权后读取状态。持久化完成范围决定哪些实例可以发布。 |

## 优先处理的审查发现

下表区分已有行为与扩展风险。优先级表示最晚在哪个玩法接入前解决。风险项需用测试验证，不代表已经观察到资产丢失或越权。

| 时点 | 源码依据与影响 | 建议处理与验证 |
| --- | --- | --- |
| G1 | [消息分发](../src/scene/scene_message.cpp)把多个系统的请求汇入 `SurfaceScene::execute`。[地表驻留](../ecs/world/surface_residents.cpp)同时包含会话、装备、建筑和设施入口。多个 Agent 同改这些文件容易覆盖校验顺序。 | 主 Agent 维护分发和绑定校验。业务 Agent 先在独立实现中提供窄接口并写用例。验证同一请求不会同时从本地和网络路径执行两次。 |
| G1 | [旅行交接](../src/scene/scene_manager.cpp)先准备目标、接管控制、转移实体，成功后移除源角色并丢弃旧输入。目标使用默认落点。当前是单角色交接。 | 保留失败时的源会话和收件箱。注入目标忙、非法地址和过期输入，检查失败前后位置、物品实例编号及绑定。G3 多人登船不能循环调用单人迁移后直接宣布全船成功。 |
| G1 至 G2 | [非地表实例](../ecs/world/cartesian_scene.cpp)仅处理受限连续移动与取消。只有太空允许纵向平移。[实例数据](../include/nautilus/scene_types.hpp)仅地表有专属载荷。当前网络另走 `send_cartesian`。 | G1 核对移动和重连。G2 先让室内服务有明确准入、交互命令、状态投影与恢复，再开放主城商店。G4 为挑战进度指定独立持久化位置。 |
| G1 至 G2 | [命令处理](../src/host/commands.cpp)按实际命令类型确定写入范围，模拟事件由库存操作标注范围。[增量捕获](../src/persistence/world_save.cpp)和[写队列](../server/world_store.cpp)共用该范围。 | 新增跨玩家或跨实例业务时，先列出全部写入方，扩展原子提交与发布边界。已有单角色写入范围不能保证双边交易原子性。 |
| G5 | [认领规则](../rules/game_rules.cpp)校验可认领条件、持有上限和搬家资格。[宿主认领](../src/host/world.cpp)更新产权和家园，达到条件时可能释放旧家园。没有购星款项结算。 | 购星单独规划付款、产权、家园选择与旧星处置。普通购买不得隐式转让旧星。模拟两个玩家同时购买、余额不足和提交失败。 |
| G6 | [目录解析](../rules/home_catalog.cpp)限定生产配方单输入、单输出。[设施实现](../ecs/systems/facility_system.cpp)取首项并通过库存回调提交队列。 | 先保持现有限制。引入多原料或多产物时，同步更改解析、批量扣料、返还、领取和恢复校验。测试最后一项不足时前面各项也不变。 |
| G7 以前 | [世界路由](../src/host/destination.cpp)的 `destination` 区分星球自动分线和显式实例选择。[旅行规则](../rules/game_rules.cpp)校验地址与跨宇宙条件。星球归属和设施授权另有判断。 | 把到访、进入挑战、建设、取物、攻击分别授权。星图可选、已落地或属于同一组织均不能代替操作授权。 |

## 关键写入规则

### 身份、驻留与旅行

- `player_id` 表示身份，`character_id` 表示持久角色，`EntityId` 用于实体归属与空间索引。角色行号、指针和会话号不得充当持久角色编号。
- 路由键为 `InstanceAddress{universe_id, instance_id}`。星球目录坐标、地表球面位姿、非地表局部米制坐标分别使用[现有类型](../include/nautilus/scene_types.hpp)。[实例配置](../config/activities.yaml)默认公共地表可分线，可认领星球只挂一份持久地表。
- 实例间通过值快照交接。[GameHost::move_player](../src/host/travel.cpp) 校验完整源绑定，成功后更新 [InstanceBinding](../include/nautilus/scene_message.hpp) 的会话与 `generation`。客户端作用域的 `epoch` 由 `PlayerSession` 管理。二者不能混用。同一地址的成功请求无需制造新代次。
- 场景忙碌时不能从其他线程直接读取角色域。跨场景决策只读取宿主目录或最近一次已发布的快照。准备阶段不得发奖、扣费或广播成功。

### 输入、模拟与资产

1. [协议](../network/game.fbs)中的 `Scope` 限定宇宙、实例与连接代次。`PlayerSession::receive` 解码后才可构造业务请求。玩家身份来自服务端绑定。
2. `post_motion` 接受符合约束的连续输入。入队成功仅表示排队，执行确认以 `movement_ack` 等结果为准。可靠的场景直发请求会先排空先前已接受的输入。组织命令由宿主另行处理。
3. `dispatch_input` 处理即时输入。`transact_asset` 处理带资产序号的显式请求。玩家新序号必须紧接上一条。旧序号只能按原玩家、原角色、原地址和请求内容重放回执。模拟产生的资产记录使用 `serial=0`，不占玩家序号。
4. `transact_asset` 的 `committed=true` 表示新回执已记入内存日志，**业务拒绝也可能占用序号**。成功与否看返回码，允许发布与否还要看持久化。超时重发沿用原序号和请求内容，主动重新尝试已拒绝的业务使用新序号。
5. 宿主通过 `collect_host` 收回变更。[WorldStore](../server/world_store.hpp) 处理结构检查点、玩家资产和模拟资产。结构变化与资产同轮发生时，由服务端主循环合并受影响范围。`ready(id)` 同时检查该实例及全局范围 0。写入失败须报告，不能让客户端看到尚未持久化的资产成功结果。

### 时间与存档

[模拟时钟](../include/nautilus/core/timing.hpp)为 50 Hz，每步 20 ms。宿主调度轮次与实例实际完成的固定步可能不同。动作与碰撞以场景步为准。当前设施生产使用现实时间毫秒，不能换用帧数推算离线收益。世界事件拟由宿主提供统一时钟，开始、截止和结算回执一同保存。

[世界存档](../src/persistence/world_save.cpp)当前严格检查 `schema_version=22`。生产队列会保存时长、速度与已完成的工作量，调速和恢复沿用同一份进度。全量与增量保存已签发的最大控制代次 `binding_generation` 和每笔事务的 `scope`。版本 21 及更早的世界存档将被拒绝。新增持久字段需同时审查完整捕获、增量、SQLite 写入与加载、恢复验证和客户端投影。先在候选状态上校验，再发布。旧开发存档不自动迁移或删除。配置沿用带中文字段说明的 UTF-8 YAML，运行时不在固定步内重复解析。

## 阅读与执行

- [20 个业务模块及接口](business-modules.md)说明现状、状态归属、依赖方向和提议的命令。
- [多 Agent 开发计划](multi-agent-plan.md)说明每批的文件写入范围、合并顺序与通过条件。
- [现有测试](../tests/)验证已有行为。完整的多人玩法按 G1 至 G10 逐项验收，不能以基础模块通过或某个场景类型存在代替。
