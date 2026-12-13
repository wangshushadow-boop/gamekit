# Nautilus 设计总览

[返回 Nautilus 项目首页](../README.md)

## 设计范围

螺屿以一个星系为主要活动范围。玩家从黑洞主城出发，在公共星球探索、在私人星球经营家园，也可以组队挑战副本或参与星域争夺。角色能在场景之间旅行，星球和设施保留各自的状态。

| 主题 | 设计内容 |
| --- | --- |
| [世界与玩法](game-design.md) | 星球类型、角色动作、飞船、工业、社会关系、安全声明与行星工程 |
| [业务模块与接口](business-modules.md) | 状态归属、模块依赖、接口约束和跨系统结算 |
| [配置校验与生效规则](configuration.md) | 跨定义约束、在线变更与存档的关系 |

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

联机客户端提交意图，由服务端校验身份并调用 C++ 宿主。客户端只接收可见范围内的状态。本地游戏通过 C ABI 访问宿主，运动预测独立于权威结算。[引擎适配层](../../../engines/README.md)负责输入、画面、界面和平台存储。

- **宿主与目录**　[GameHost](../include/nautilus/game_host.hpp)维护在线绑定、全局时钟和物品编号序列。[WorldDirectory](../include/nautilus/ecs/world/world_directory.hpp)记录宇宙、星球、场景定义、实例挂载和实体归属。角色所有者、当前控制者、驻留地、家园和星球所有权分别维护。
- **场景与调度**　[SceneManager](../src/scene/scene_manager.cpp)调度各活动实例。不同实例可并行推进，同一实例同时只有一个写入者。忙碌的实例跳过本轮调度。跨场景决策只能读取宿主目录或已发布的快照。
- **角色与场景资产**　每个实例独占一个 [CharacterDomain](../include/nautilus/ecs/world/character_domain.hpp)，宿主另行保管未驻留角色。角色数值、背包、装备、快捷栏、钱包和图鉴随角色旅行，建筑、仓库、商店和生态留在原实例。

## 身份、驻留与旅行

`player_id` 标识玩家，`character_id` 标识持久角色，`EntityId` 标识运行实体。实例地址由宇宙编号和实例编号组成。星图坐标、地表球面位姿与其他场景的局部米制坐标使用[不同的数据类型](../include/nautilus/scene_types.hpp)。

1. **选择目的地**　[路由](../src/host/destination.cpp)只接受星球或实例两种入口之一。指定星球时优先保留玩家所在分线，否则选人数最少的地表，人数相同取编号最小者。公开分线可以直接指定，私人地表只能从星球入口进入。可认领星球只挂载一份持久地表。
2. **交接角色**　[旅行请求](../src/host/travel.cpp)须匹配完整源绑定并符合旅行规则。目标实例用值快照准备角色并接管控制，实体归属转移成功后才清理源角色和旧输入。目标忙碌、地址非法或准备失败时，源绑定、输入和资产保持不变。
3. **切换控制权**　换场成功后，宿主更新会话并签发新的绑定代次 `generation`。同址成功保留原代次。网络作用域的 `epoch` 由 [PlayerSession](../server/player_session.cpp) 管理，仅在当前连接内有效。旧连接不能操作或释放新绑定。
4. **断线与重连**　默认断线时卸载运行实体，保留角色和上次地点。重新登录优先使用仍然有效的上次地址。宿主重启后从存档中的最大绑定代次继续分配。

## 输入、预测与战斗

[联机协议](../network/game.fbs)用 `Scope` 限定宇宙、实例和连接代次。玩家身份取自服务端绑定。场景按顺序处理连续输入与可靠请求，直接发往场景的可靠请求先排空此前接受的输入。组织操作由宿主处理。

- 地表模拟按 [50 Hz 固定步](../include/nautilus/core/timing.hpp)推进，每步 20 毫秒。动作和碰撞以实例实际完成的步数为准。太空、室内和副本采用局部坐标，只有太空允许自由纵向平移。
- [角色模拟](../ecs/systems/actor_simulation.cpp)依次处理输入与换装、碰撞刷新、运动、命中和收尾。固定步内角色行保持稳定。玩家和 NPC 使用相同的动作准入规则。
- 移动入队后，只有实际处理的有效输入才推进 `movement_ack`。位置和空间索引同步更新。[本地预测](../ecs/world/actor_prediction.cpp)只推进本机角色，校正时恢复权威快照并重放尚未确认的输入。
- 近战和冲撞命中须匹配当前动作，按来源、动作序号和目标去重。已发射的投射物由飞行实体结算。客户端预测无权修改生命、奖励或库存。

## 资产回执与持久化

[资产命令](../src/host/commands.cpp)区分请求是否记账、业务是否成功、结果是否可以发布。

| 环节 | 规则 |
| --- | --- |
| 记账 | 玩家请求序号必须连续。`committed=true` 表示内存日志已有新回执，业务拒绝也可能占用序号。模拟产生的记录使用 `serial=0`，不占玩家序号 |
| 业务结果 | 返回码决定成败。失败操作和原格移动不增加库存修订号。超时重发沿用原序号，主动重试已拒绝的操作使用新序号 |
| 回执重放 | 玩家、角色、原地址、序号和请求内容均匹配时只返回原结果。内容冲突返回 `NAUTILUS_STALE_REVISION`。恢复快照不会再次触发资产事件 |
| 持久化与发布 | 事务的 `scope` 区分角色（0）、角色与场景（1）、组织关系（2）。[写队列](../server/world_store.cpp)合并同轮结构和资产变更的影响范围。实例和全局写入均就绪后，服务端才发布相关结果 |

[世界存档](../src/persistence/world_save.cpp)严格校验 `schema_version=22`，旧版本不自动迁移或删除。完整存档和增量都保留最大绑定代次 `binding_generation` 与事务写入范围。恢复时先校验候选状态，通过后再替换运行中的世界。

设施生产使用现实时间毫秒。队列保存配方、时长、速度和已完成的工作量，调速、离线和恢复都沿用同一份进度。
