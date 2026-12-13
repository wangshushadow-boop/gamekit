# Nautilus 游戏整体架构

[设计总览](README.md) · [世界与玩法](game-design.md) · [业务模块与接口](business-modules.md) · [配置校验与生效规则](configuration.md)

**Nautilus 采用混合式 ECS。** M01–M30 决定每份状态归谁、谁能修改。场景内的实体、组件和系统（ECS）负责批量推进活动对象。需要独立生命周期、事务或专用数据结构的状态由业务服务管理。两种方式可以在同一模块内配合。

| 要找的内容 | 图与入口 |
| --- | --- |
| 重构边界 | [整体分层](#整体分层) · [当前目录](#当前目录) · [目标业务目录](#目标业务目录) · [接口与实现位置](#接口与实现位置) |
| 实体如何运行 | [混合式 ECS](#混合式-ecs) · [组件与系统契约](#组件与系统契约) · [场景步与提交](#场景步与提交) · [运行目录](#运行目录) |
| 模块如何协作 | [职责与运行方式](business-modules.md#职责与依赖) · [业务依赖图](#业务依赖图) · [通用能力接入图](#通用能力接入图) · [各模块接口](business-modules.md#业务接口草案) |
| 联机如何运行 | [部署](#客户端与服务端部署) · [服务端内部](#运行入口与代码边界) · [旅行交接](#身份驻留与旅行) · [并行调度](#调度输入与战斗) |
| 数据如何流动 | [保存与恢复](#资产回执与持久化) · [客户端同步](#客户端同步与预测) · [动态调参](#配置资源与工具) · [重构顺序](#目标架构与实现顺序) |

## 整体分层

下图展示 **Nautilus 的目标架构**。箭头表示请求或结果的流向。业务服务是核心内的 C++ 对象，按状态归属放在宿主或实例内。M01–M30 贯穿这些运行位置，编号与进程、线程、系统数量无关。

```mermaid
flowchart TB
    Server["nautilus_server · 会话与管理入口"]
    Local["nautilus_api · 本地入口"]
    subgraph Core["nautilus_core"]
        Host["GameHost · 世界时钟、命令与跨实例提交"]
        Host --> Global["宿主业务 · 目录、产权、组织及未驻留数据"]
        Host --> Manager["SceneManager · 装配、调度与写权限"]
        subgraph Instance["一个场景实例 · 太空、地表、室内或副本"]
            Step["场景编排 · 输入、规则版本、时间"] --> Systems["ECS 系统 · 查询与批量推进"]
            Step -->|命令或到期任务| Services["实例业务 · 角色资产、生产队列、地形等"]
            World["实体与组件存储"] -->|本阶段组件视图| Systems
            Systems -->|意图与观测| Rules["所属业务规则 · 计算与判定"]
            Rules --> Commit["实例提交 · 按状态归属写入"]
            Services -->|业务变更| Commit
            Commit -->|更新运行字段与结构| World
        end
        Manager -->|每个活动实例独立运行| Step
        Commit -->|已提交状态| Output["快照、增量与回执"]
        Global --> Output
    end
    Server --> Host
    Local --> Host
    Output --> Save["WorldStore · 持久化"]
    Output --> View["可见性投影与本地查询"]
```

上图省略跨实例操作的准备和复核。涉及多个写入方时由宿主协调，见[旅行交接](#身份驻留与旅行)和[资产提交](#资产回执与持久化)。[运行入口与代码边界](#运行入口与代码边界)单独展示现有实现。

## 混合式 ECS

**现有基础。** [EntityRegistry](../include/nautilus/ecs/world/entities.hpp) 在世界范围登记运行编号、种类和所属实例。[ActorWorld](../include/nautilus/ecs/world/actor_world.hpp) 在场景内按 [ActorRuntime](../include/nautilus/ecs/components/actor_runtime.hpp) 连续行存储角色，`each<C...>` 从行中选出具备所需组件的对象。[ActorSimulation](../ecs/systems/actor_simulation.cpp) 编排角色阶段，[CharacterDomain](../include/nautilus/ecs/world/character_domain.hpp) 管理角色相关数据。角色模拟沿用这条路径。M01–M30 按[业务目录](#目标业务目录)组织，跨实例写入由宿主统一协调。

- 装配时用 `ActorRequirements` 指定必需组件。在 `each`、`visit_at` 和角色固定步中只借用组件内容。用 [ActorChanges](../include/nautilus/ecs/world/actor_changes.hpp) 按实体编号排队增删，解锁后校验整批和结构版本。控制权或表结构已变化时重新查询、重新规划。重生队列按编号交给生命周期系统逐个提交。
- 静态注册表按阶段串行执行。[SystemAccess](../include/nautilus/ecs/systems/system_access.hpp) 在编译期检查同阶段声明的读写集合。它不分析函数体，新增系统需同步更新声明和时序测试。运动采样和结果按本步、表版本、槽位与编号交接，全部运动完成后才能消费接触结果。

**重构目标。** 每个活动实例有独立的运行世界（World），可以包含角色表、载具表、设施表等。World 表示实例的访问和生命周期边界，允许沿用类型各异的存储。地表分线互不借用活动对象，休眠实例保留可恢复状态，无需常驻整套活动实体。世界级目录和组织数据独立于实例装卸。

### 组件与系统契约

| 角色 | 负责什么 | 约束 |
| --- | --- | --- |
| 实体（Entity） | 标识一个可独立创建、查询、迁移或退场的运行对象 | 持久角色、行星、订单等沿用各自业务编号。需要场景表现或模拟时通过稳定编号关联运行实体，禁止把数组下标当身份 |
| 组件（Component） | 保存系统按实体读写的运行数据，如位姿、动作阶段、感知记忆，或指向业务对象的编号 | 每个可写字段归一个业务所有。只读派生值标明来源和失效条件。组件不发请求、不访问数据库、不持有其他实例的指针 |
| 系统（System） | 在指定阶段筛选组件、获取只读输入、批量调用规则，提交本域结果或输出意图 | 声明时间依据、必需和可选组件、读写集、执行顺序及输出。不得借整行访问绕过权限，不自行保存另一份跨步业务进度 |
| 业务服务 | 持有钱包、物品、关系、工程计划、图或网格等独立状态，校验命令并提供查询 | 按[业务接口](business-modules.md#公共接口约定)提供限定值、计划和提交结果。组件只需编号时，不复制整份账本、队列或地形 |
| 场景编排 | 确定本步能运行哪些系统、如何衔接阶段、何时提交结构变化 | 同一实例同一时刻只有一个写入者。宿主负责跨实例协调，组件查询不扩大业务依赖权限 |

**选择存储时先看访问方式。** 每步一起读写的位姿、速度等可随行存放。只在少数对象上出现的状态按需装配。跨场景存续、需要事务或按区域查询的数据优先用独立服务。先沿用已有注册表和查询接口，只有测量确认遍历或内存成为瓶颈时，再局部拆分组件池或按列存储。通用模块无需识别 Nautilus 的 World，也不要求引入第三方 ECS 框架。

### 场景步与提交

下图展示目标执行顺序，箭头表示先后关系。某个实例只运行已装配且本次到期的系统。不同场景无需在同一个全局屏障等待。

```mermaid
flowchart TD
    Begin["取得实例写权限 · 固定本步规则版本和输入批次"] --> Intent["玩家输入、到期的 AI 决策与已有指令"]
    Intent --> Prepare["状态、动作准入与换装"]
    Prepare --> Move["刷新碰撞环境 · 推进全部参与者的运动和空间索引"]
    Move --> Resolve["按更新后的位置判定接触与交互"]
    Resolve -->|本实例可独立完成| Apply["状态所有者复核并应用结果"]
    Resolve -->|涉及其他实例| Pending["记录候选计划 · 保留原状态"]
    Apply --> Flush["提交已批准的创建、退场和组件增删"]
    Pending --> Flush
    Flush --> Finish["发布本步已提交状态 · 交还写权限"]
    Finish -->|有待处理计划| Review{"宿主取得相关写权限并复核"}
    Review -->|通过| Confirm["一起提交并记录结果"]
    Review -->|拒绝| Reject["放弃计划 · 保留原归属"]
```

- **遍历期间固定成员。** 必需组件缺失就跳过该实体，可选组件缺失按系统契约处理。组件引用只在本次访问有效。字段更新可按阶段对后续系统可见，增删实体或组件统一延后，下一步才能参与新一轮查询。已失效对象在本步后续阶段按生命周期过滤。
- **给冲突指定顺序。** 每个系统注明读上个已提交版本还是本步上一阶段结果。相同资源的竞争按业务优先级、已接受的请求顺序和稳定编号裁决，禁止依赖容器遍历或工作线程完成顺序。过期目标、重复退场和失效绑定不得作用于新对象。
- **区分结构提交与业务提交。** 延迟增删只保证遍历稳定。涉及扣款、入库、产权等操作，须先由对应业务确认整笔变更。跨实例计划未获批准时，本地不能提前移除实体、发布成功或派生奖励。
- **保留不同时间依据。** 运动用实例实际步，感知可以降频，设施生产按作业时钟结算。休眠恢复由业务按已结算区间补算，避免重放每个动作步。各时钟和现有阶段见[调度、输入与战斗](#调度输入与战斗)。

### 一个实体如何参与多个系统

以下是移动型 NPC 的目标读写契约。表中的组件名描述职责，具体类型随实现确定。场景把本阶段的输出传给下一阶段，执行顺序不产生反向接口依赖。

| 系统与时机 | 必需输入 | 可选输入与缺省行为 | 允许写入与交接 |
| --- | --- | --- | --- |
| M18 决策，到达决策步时 | AI 控制资格、感知记忆、上次已提交的位姿 | 无临时指令时按当前日程选择行为 | 更新记忆，向场景提交意图并标明有效步。玩家接管后停止 AI 决策并丢弃旧意图 |
| M04 运动，每个实例模拟步 | 可运动对象的位姿、速度、参考系 | 无有效移动意图时按零主动输入推进，仍处理重力和碰撞 | 同步写回位姿、速度、支撑和空间索引。玩家与 NPC 走同一路径 |
| M05 接触判定，全员运动完成后 | 当前动作阶段、目标和本步运动结果 | 缺少能力组件的对象不进入相应技能查询 | 更新动作进度和命中记录，输出效果给场景。生命值由 M03 复核写入 |

若 M18 查询 M04 的运动结果，读的是前一已提交步。M04 消费场景转交的意图，无需查询 M18。与此类似，星球的场景实体可以引用天体编号和工程编号，M20 的轨迹预览不能直接写入 M01 的星图位置。

## 当前目录

以下只展开 [games/nautilus/](../) 的主要源码和数据。两个客户端位于各自的引擎适配目录，部署图标出它们与游戏的连接。

```text
games/nautilus/
├── CMakeLists.txt              # 核心、C 接口、服务端和测试目标
├── sources.cmake               # 共享业务源文件清单
├── nautilus_api.exports        # 对外导出符号
├── config/                     # 游戏规则和对象定义
│   └── definitions/
├── docs/                       # 玩法、架构、业务接口和配置约束
├── include/nautilus/           # 现有 C 入口、宿主和内部 C++ 声明
├── rules/                      # 配置装配、目录解析和游戏规则
├── ecs/
│   ├── components/             # 实体运行状态
│   ├── systems/                # 角色、战斗、设施、经济等系统
│   └── world/                  # 角色域、场景实现和世界查询
├── src/
│   ├── business/               # M01–M30 业务实现
│   ├── nautilus_api.cpp        # C ABI 实现
│   ├── host/                   # 绑定、命令、旅行与跨场景操作
│   ├── scene/                  # 实例装配、消息与调度
│   ├── controllers/            # 操作意图
│   ├── core/                   # 系统调度
│   ├── spatial/                # 空间查询和运动
│   ├── surface/                # 地表模拟、碰撞与预测
│   └── persistence/            # 保存、恢复与校验
├── network/                    # FlatBuffers 协议
├── server/                     # 联机进程、会话、投影和数据库
│   └── admin/                  # 管理通道
└── tests/                      # 游戏规则和联机测试
```

## 运行目录

下图只展开 Nautilus 的混合式 ECS 与业务代码。新增业务规则按[目标业务目录](#目标业务目录)归档，运行层按组件和系统组织，无需镜像 30 套目录。

```text
games/nautilus/
├── include/nautilus/
│   ├── ecs/                         # 核心内部声明，按需与 ecs/ 实现对应
│   │   ├── components/              # 运行字段、状态值和业务编号引用
│   │   ├── systems/                 # 系统输入、查询端口、结果与阶段入口
│   │   └── world/                   # 实体登记、实例存储、查询与生命周期
│   └── business/<组>/<模块>.hpp     # 跨业务只读结果、命令和计划
├── ecs/
│   ├── components/                  # 数据初始化及局部校验，简单值类型只需头文件
│   ├── systems/                     # 按对象集或阶段批量执行
│   └── world/                       # 行存储、索引、延迟结构变更和实例内适配
├── src/
│   ├── core/                        # 时间与调度参数
│   ├── scene/                       # 实例装配、系统顺序、步边界及写权限
│   ├── host/                        # 世界级协调、跨实例交接和多方提交
│   ├── business/<组>/<模块>/        # 各域规则、业务服务与私有状态
│   └── persistence/                 # 保存、恢复编排和索引重建入口
└── tests/
    ├── ecs/                         # 新增组件查询、系统顺序与生命周期用例
    ├── business/<组>/               # 各域规则与拒绝用例
    └── scenarios/                   # G1 玩家操作和连续世界回归
```

系统按主要操作命名，组件按所保存的状态命名。现有类型如 `MotionState`、`AIState` 继续承担对应职责。新增系统在声明旁列出[读写契约](#一个实体如何参与多个系统)，由场景显式装配。新增组件须同时指定归属模块、创建与移除条件，以及保存、同步或重建方式。

以 M04 为例，位姿和速度的声明放在 `include/nautilus/ecs/components/`，运动系统在 `ecs/systems/` 批量取数和回写，运动规则放在 `src/business/simulation/motion/`。场景装配系统，系统调用公开业务接口，规则接收值和受限查询。业务层不反向遍历 World。M11 这类以命令驱动的模块可直接由宿主或场景调用，无需占用每步调度。

## 目标业务目录

下图列出 [C++ 业务实现](../src/business/)与[公开头文件](../include/nautilus/business/)的对应关系。每个叶目录对应一个业务编号。组名用于导航，目录位置不授予调用或写入权限。状态归属、可读上游和通用模块选型以[业务职责表](business-modules.md#职责与依赖)为准。

```text
games/nautilus/src/business/
├── simulation/                  # 世界、角色与场景
│   ├── world_directory/         # M01 世界目录
│   ├── scene_travel/            # M02 场景与旅行
│   ├── characters/              # M03 玩家与角色
│   ├── motion/                  # M04 运动
│   ├── combat/                  # M05 动作与战斗
│   └── items/                   # M06 物品与装备
├── expedition/                  # 出行、探索与挑战
│   ├── vehicles/                # M07 飞船与载具
│   ├── space_travel/            # M21 航行与交通
│   ├── exploration/             # M08 探索与资源
│   ├── quests/                  # M12 任务与对话
│   ├── dungeons/                # M13 副本挑战
│   └── world_events/            # M19 世界事件
├── industry/                    # 环境、建设与生产
│   ├── environment/             # M17 环境与生态
│   ├── terraforming/            # M22 地形与星球改造
│   ├── construction/            # M09 自由建设
│   ├── supply_networks/         # M23 能源与物流网络
│   ├── production/              # M10 工业生产
│   └── planetary_engineering/   # M20 行星工程
├── civilization/                # 经营、居民与科研
│   ├── payments/                # M11 经济与结算
│   ├── commerce/                # M24 市场与商业经营
│   ├── population/              # M16 居民与文明
│   ├── npc/                     # M18 非玩家角色
│   ├── research/                # M25 科研与技术
│   ├── city_services/           # M29 城市与公共服务
│   └── offline/                 # M30 离线发展与代管
└── community/                   # 社会、产权与冲突
    ├── social/                  # M14 社会关系
    ├── diplomacy/               # M28 势力与外交
    ├── property/                # M15 产权与保护
    ├── law_enforcement/         # M26 星际治安
    └── warfare/                 # M27 星际战争与争夺
```

## 接口与实现位置

从上图取出相对路径 `<组>/<模块>`。以 M22 为例，`industry/terraforming` 同时确定公开头文件、实现和测试位置。

```text
games/nautilus/
├── include/nautilus/business/industry/terraforming.hpp   # 业务间可见的 C++ 声明
├── src/business/industry/terraforming/                   # 只有本模块包含私有头
│   ├── terraforming.cpp                                 # 规则、计划与状态更新
│   └── …                                                # 按需拆出局部算法和私有类型
└── tests/business/industry/terraforming_test.cpp         # 本模块规则与失败用例
```

- **公共入口**　每个模块使用 `include/nautilus/business/<组>/<模块>.hpp`，命名空间为 `nautilus::business::<组>::<模块>`。只公开调用需要的值类型、只读查询和操作声明。[公共接口约定](business-modules.md#公共接口约定)定义使用权限。客户端沿用 C ABI 或网络协议，业务头文件不作为客户端 SDK。
- **私有实现**　`src/business/<组>/<模块>/` 放模块状态、计算与内部头文件。上游只通过公开头引用，禁止包含其他模块的私有头。公共声明中不出现引擎对象、网络连接、SQLite 句柄或可写组件容器。
- **构建与测试**　继续使用 `nautilus_core` 和 [sources.cmake](../sources.cmake)。通用业务实现只登记一次，平台专用目标按 [CMake](../CMakeLists.txt) 装配。测试落在 `tests/business/<组>/<模块>_test.cpp`，跨实例、协议与恢复用例保留在游戏测试层。按实际迁移创建文件，不批量生成空目录。

### 现有代码如何迁移

| 当前落点 | 保留在原层 | 业务目录的职责 |
| --- | --- | --- |
| [宿主](../src/host/)与[场景](../src/scene/) | 应用入口、执行顺序、写权限和多方提交 | M01 的目录规则、M02 的分线和旅行规则。场景管理器执行交接，不另存一份驻留关系 |
| [角色与系统](../ecs/) | 运行实体、组件存储、固定步编排和查询适配 | 按状态归属拆出 M03–M06、M08–M12、M17、M18 等规则。系统从模块取得结果后在唯一写入点应用 |
| [空间](../src/spatial/)与[地表](../src/surface/) | 坐标转换、碰撞接入和预测调用 | 共享 M04 运动与 M05 动作推进，接触、伤害和资产结算由权威端执行 |
| [规则](../rules/)与[配置](../config/README.md) | YAML 解析、继承、跨文件引用和整套规则发布 | 模块持有本域的类型约束与运行时校验。业务目录调整不要求同步移动 YAML |
| [协议](../network/game.fbs)、[服务端](../server/)与[持久化](../src/persistence/) | 编解码、认证、投影、存储和恢复编排 | 模块提供可保存的状态值与恢复校验。交易资格、任务结果与奖励归属放回相应业务 |

[WorldServices](../include/nautilus/world_services.hpp) 由单个 GameHost 持有。[业务快照](../src/host/world_services.cpp)随完整世界或增量保存。恢复先重建目录、驻留与业务引用，再恢复本地控制，避免在业务检查点读取前触发登录交接。涉及场景和目录的跨域提交由宿主标记共同检查点。后续迁移仍按操作切换调用、构建清单和测试，避免两处同时写入同一份状态。

## 业务依赖图

以下三图合起来覆盖 M01–M30。箭头从使用方向上游，跨图用相同编号衔接。图中省去已有其他路径可达的连线，方便判断改动影响范围。**直接调用权限只由职责表决定。** 例如 M20 经 M10 可以追溯到 M09，但 M20 没有直接读取 M09 的权限。编码时逐项查[直接上游表](business-modules.md#职责与依赖)。

### 角色与远征

```mermaid
flowchart TD
    M05["M05 战斗"] --> M04["M04 运动"]
    M05 --> M06["M06 物品"]
    M21["M21 航行"] --> M07["M07 载具"]
    M07 --> M04
    M07 --> M06
    M04 --> M02["M02 场景"]
    M04 --> M03["M03 角色"]
    M04 --> M17["M17 环境"]
    M06 --> M03
    M13["M13 副本"] --> M12["M12 任务"]
    M13 --> M14["M14 社交"]
    M12 --> M08["M08 探索"]
    M08 --> M02
    M08 --> M06
    M08 --> M17
    M19["M19 事件"] --> M02
    M19 --> M14
    M19 --> M17
    M14 --> M03
    M17 --> M01["M01 目录"]
    M03 --> M01
    M02 --> M01
```

### 产权与建设

```mermaid
flowchart TD
    M18["M18 NPC"] --> M05["M05 战斗"]
    M18 --> M16["M16 居民"]
    M27["M27 战争"] --> M05
    M27 --> M07["M07 载具"]
    M27 --> M09["M09 建设"]
    M27 --> M26["M26 治安"]
    M26 --> M15["M15 产权"]
    M16 --> M09
    M09 --> M02["M02 场景"]
    M09 --> M06["M06 物品"]
    M09 --> M22["M22 改地"]
    M22 --> M15
    M22 --> M17["M17 环境"]
    M15 --> M28["M28 外交"]
    M28 --> M14["M14 社交"]
```

### 供给与经营

```mermaid
flowchart TD
    M20["M20 行星工程"] --> M10["M10 生产"]
    M30["M30 离线"] --> M10
    M30 --> M24["M24 经营"]
    M30 --> M26["M26 治安"]
    M29["M29 城市"] --> M12["M12 任务"]
    M29 --> M24
    M10 --> M23["M23 供能物流"]
    M10 --> M25["M25 科研"]
    M24 --> M11["M11 结算"]
    M24 --> M23
    M25 --> M08["M08 探索"]
    M25 --> M16["M16 居民"]
    M23 --> M09["M09 建设"]
    M23 --> M21["M21 航行"]
    M11 --> M06["M06 物品"]
```

## 通用能力接入图

图中是 **Nautilus 侧的目标调用路径**。高频系统和按请求执行的服务都能使用独立能力。组合事务只协调它负责的资源，跨主体持久化和回执仍由宿主负责。各能力的实现与接入状态见[通用能力变更](business-modules.md#通用能力变更)。

```mermaid
flowchart LR
    Scene["实例编排"] --> Move["运动系统"]
    Move -->|运动输入与环境样本| Motion["M04 运动规则"]
    Motion --> Calc["重力采样、位移计算与碰撞查询"]
    Scene --> Work["M22 施工计划"]
    Work --> Surface["地形与水量计算"]
    Scene --> Build["M09 支撑复核"]
    Build --> Support["构件连接与失撑预览"]
    Host["宿主协调"] --> Order["M24 合同与交割计划"]
    Order -->|宿主复核后交付| Pay["M11 结算与 M06 物资交付"]
    Pay --> Trade["托管组合接口"]
    Trade --> Wallet["资金冻结与划拨"]
    Trade --> Stock["库存锁定与交付"]
```

## 客户端与服务端部署

下图表示现有进程和通信通道。[启动脚本](../../../scripts/local-dependencies.md)在 Linux 上运行独立服务端，Windows 主机通过 WSL 托管。房主和访客通过相同协议接入。

```mermaid
flowchart TD
    G["Godot 桌面客户端"] --> Wire["WebSocket 登录与信令 / WebRTC 游戏通道"]
    W["Three.js 网页客户端"] --> Wire
    Wire --> Server["nautilus_server"]
    Admin["管理网页"] -->|HTTP| Tool["配置工具进程"]
    Tool -->|同用户 Unix 套接字| Server
    Server -->|WorldStore| DB[("SQLite 世界存档")]
    Server -->|加载| Rules["随包游戏配置"]
```

[Godot](../../../engines/godot/nautilus/README.md) 与 [Three.js](../../../engines/threejs/nautilus/README.md) 分别负责设备输入、镜头、动画和界面。图中的协议标识通信路径，客户端直接连接服务端。管理通道单独鉴权，玩家加入码不授予调参权限。

## 运行入口与代码边界

图中展示当前[服务端](../server/)内部的数据流。会话将已校验的请求交给 [GameHost](../include/nautilus/game_host.hpp)，服务端主循环负责存储和发布。

```mermaid
flowchart TD
    Session["PlayerSession 与服务端主循环"]
    Session -->|校验并派发| Host["GameHost"]
    Host --> Directory["WorldDirectory 与实体登记"]
    Host --> Manager["SceneManager"]
    Manager --> Composer["SceneComposer"]
    Composer --> Surface["SurfaceScene 地表"]
    Composer --> Cartesian["CartesianScene 太空 / 室内 / 副本"]
    Surface --> Domain["每个实例独立的 CharacterDomain"]
    Cartesian --> Domain
    Surface --> Actors["ActorWorld 与 ActorSimulation"]
    Host -->|快照与增量| Persistence["主循环收集变更"]
    Persistence -->|提交写入| Store["WorldStore 写队列与 SQLite"]
    Store -->|相关写入已完成| Session
    Session -->|按玩家筛选| View["实例投影"]
    View -->|WorldFrame / Motion| Wire["玩家通道"]
```

另一路入口是[本地 C ABI](../include/nautilus/nautilus_api.h)。`nautilus_api` 可在调用方进程内创建本地宿主，通过提交输入、同步更新和读取快照运行游戏。当前本地视图只支持地表。联机客户端调用其中的运动预测接口时，预测结果只服务于本机表现。构建目标及可选物理后端见 [CMake](../CMakeLists.txt)。

## 身份、驻留与旅行

[世界目录](../include/nautilus/business/simulation/world_directory.hpp)把对象与关系分开记录。`player_id` 标识玩家，`character_id` 标识持久角色，`EntityId` 标识运行实体。角色归谁、由谁控制、驻留在哪里分别判断。星球的所有者、玩家家园和星球在星图上的位置也各有独立记录。

场景定义描述空间类型，一份定义可按规则创建多个实例。实例挂载到宇宙，地表还要关联星球。[实例地址](../include/nautilus/scene_types.hpp)由宇宙编号和实例编号组成。星图坐标、地表球面位姿和其他场景的局部米制位姿分开使用。公共地表可以分线，可认领星球只挂载一份持久地表。

每个实例独占一个 [CharacterDomain](../include/nautilus/ecs/world/character_domain.hpp)，宿主另行保管未驻留角色。角色数值、背包、装备、快捷栏、钱包和图鉴随角色旅行。建筑、仓储、商店和生态留在原实例。

[登录](../src/host/game_host.cpp)优先使用有效驻留地或上次地址。[旅行路由](../src/host/destination.cpp)接受星球或实例两种入口之一。星球入口优先保留所在分线，否则选人数最少的地表，平局取编号最小者。公开分线可直接指定，私人地表走星球入口。

下图展示[跨实例旅行](../src/host/travel.cpp)的提交点。[交接计划](../src/scene/scene_transfer.cpp)只携带源绑定、目标地址、实体编号和本地视图标记。同址成功沿用原绑定，不进入此流程。

```mermaid
sequenceDiagram
    participant P as 玩家会话
    participant H as GameHost
    participant M as SceneManager
    participant S as 源实例
    participant T as 目标实例
    P->>H: 请求旅行，携带完整源绑定与目的地
    H->>H: 校验绑定、地址与旅行资格
    H->>M: 查询两端写权限与实体归属
    M-->>H: 返回交接计划
    H->>M: 按需激活目标
    H->>H: 复核源绑定、代次与本地视图
    H->>M: 提交计划，重查两端权限和归属
    alt 两端可用
        M->>S: 捕获角色和随身资产
        S-->>M: 值快照，源角色暂时保留
        M->>T: 暂存角色并准备控制会话
        alt 准备成功且实体归属转移成功
            M->>S: 移除源角色并丢弃旧输入
            M-->>H: 返回目标会话
            H->>H: 替换在线绑定并递增 generation
            H-->>P: 绑定新地址，更新连接 epoch
        else 准备或归属转移失败
            M->>T: 若已暂存则撤销副本
            M-->>H: 保留源角色、会话和输入
            H-->>P: 未换场
        end
    else 忙碌或目标不可用
        M-->>H: 不执行交接
        H-->>P: 保持原绑定
    end
```

图中返回的是内存交接结果，对客户端发布还受[持久化](#资产回执与持久化)约束。绑定代次 `generation` 由宿主签发，[PlayerSession](../server/player_session.hpp) 的 `epoch` 只在当前连接内有效。复用会话号时旧绑定仍然失效。

[默认断线策略](../config/runtime.yaml)卸载角色并保留上次地址。空闲且无驻留者的按需实例可交回进度并休眠。再激活时，[SceneComposer](../src/scene/scene_composer.cpp)根据生成快照和进度装配场景，管理器重建掉落物空间索引。

## 调度、输入与战斗

[服务端主循环](../server/server_host.cpp)按 [20 毫秒固定步](../include/nautilus/core/timing.hpp)调度，目标频率 50 Hz。下面以两个空闲实例和一个尚未交回结果的实例为例。分支表示可并行执行的任务，实际并发由执行器决定。

```mermaid
flowchart TD
    Poll["收取已完成任务，交回写权限"] --> Input["处理可访问实例的请求"]
    Input --> Tick{"到达调度步？"}
    Tick -->|否| Poll
    Tick -->|是| Scan["轮换起点，逐个检查活动实例"]
    Scan --> A["地表 A 空闲，提交一步"]
    Scan --> B["室内 B 空闲，提交一步"]
    Scan --> C["地表 C 仍忙，跳过本轮"]
    A --> Done["完成的实例独立交回结果"]
    B --> Done
    C --> Wait["原任务继续，不追加补帧"]
    Wait --> Done
    Done --> Poll
```

[调度器](../src/scene/scene_manager.cpp)对同一实例只允许一个写入者。普通轮询无需等待所有实例一起完成。工作线程抛错时，收集端上报异常并隔离故障实例，重试收集可取回其余实例的结果。单机同步推进按整批交回权限。故障实例或失败的单机批次须从有效存档重建宿主。跨场景决策只读取宿主目录或已发布的快照，涉及多份可变状态的操作要等相关实例交回写权限。

| 时间依据 | 现有用途 |
| --- | --- |
| 宿主调度步 | 记录世界进度。休眠地表激活时，按宿主步与保存步之差推进果丛和资源恢复 |
| 实例实际完成的步 | 推进动作、移动和碰撞。忙碌实例的角色不会因宿主多调度了一轮而跳过动作阶段 |
| 现实时间毫秒 | [设施生产](../ecs/systems/facility_system.cpp)保留配方、时长、速度和已完成工作量。离线、恢复和调速沿用同一份队列进度 |

[协议](../network/game.fbs)中的 `Scope` 限定宇宙、实例和连接内的代次。[会话](../server/player_session.cpp)检查作用域、序号、通道和参数，再由宿主按[消息](../include/nautilus/scene_message.hpp)派发。组织操作留在宿主。连续移动和瞄准可以入队，直接交给[场景](../src/scene/scene_message.cpp)的可靠请求先排空此前接受的输入。入队本身不推进 `movement_ack`，只有实际处理成功的连续移动输入才得到确认。

地表的 [ActorSimulation](../ecs/systems/actor_simulation.cpp) 在同一步内保持角色列表和索引稳定。玩家和 NPC 共用动作准入规则。先处理状态、输入和换装，再刷新碰撞，所有角色完成运动后才判定命中并收尾。位置与空间索引同步更新。近战与冲撞须匹配当前动作，按来源、动作序号和目标去重。已发射的投射物由飞行实体结算。

[CartesianScene](../ecs/world/cartesian_scene.cpp) 目前提供太空、室内和副本的角色驻留与局部移动，只有太空允许自由纵向平移。飞船驾驶、队伍副本进度和黑洞主城服务仍需分别实现。

## 资产回执与持久化

玩家领取设施产物时，场景核对距离、权限、任务编号和进度。物品入包与队列变更一起提交。背包装不下时保留可领任务。该操作影响角色与场景，服务端要一起保存背包、队列、领取历史和回执。

| 环节 | [资产命令](../src/host/commands.cpp)的约束 |
| --- | --- |
| 记账 | 玩家的资产序号必须连续。`committed=true` 表示内存日志新增回执，业务拒绝也可能占用序号。模拟产生的记录使用 `serial=0`，不占玩家序号 |
| 判断结果 | 返回码决定业务成败。失败操作和原格移动不增加库存修订号。超时重发沿用原资产序号，主动重试已拒绝的操作使用新序号 |
| 查重 | 玩家、角色、原地址、序号和请求内容均匹配时返回原结果。换场后的迟到请求只查原回执。内容冲突返回 `NAUTILUS_STALE_REVISION` |
| 确定写入范围 | [AssetWriteScope](../include/nautilus/universe_types.hpp) 区分角色（0）、角色与场景（1）、组织关系（2）。单个玩家的现有增量无法表达多方结算 |

```mermaid
flowchart TD
    Change["已记账的资产变化"] --> Delta["按写入范围生成增量"]
    Travel["登录、退出或换场"] --> Check["结构检查点"]
    Idle["所有实例空闲"] --> Full["完整保存"]
    Delta --> Queue["WorldStore 有界写队列"]
    Check --> Queue
    Full --> Queue
    Queue --> Tx{"SQLite 批次事务成功？"}
    Tx -->|否| Stop["报告错误，停止发布受影响结果"]
    Tx -->|是| DB[("已提交的世界记录")]
    DB --> Ready["相关写入全部完成后发布"]
    DB -->|重启| Read["组装完整世界文档"]
    Read --> Valid{"版本、引用、归属和编号有效？"}
    Valid -->|否| Reject["拒绝启用候选世界，保留存档"]
    Valid -->|是| Resume["重建索引，恢复绑定代次与回执"]
```

[WorldStore](../server/world_store.cpp) 将同轮相互依赖的结构和资产变化一起保存。普通运动另有周期保存，无需每步等待磁盘。

- **跨域提交**　[WorldServices](../include/nautilus/world_services.hpp) 由每个 GameHost 独占。主线程在写入前复核绑定、成员资格、目录和业务版本，先准备候选结果。涉及钱包、背包、产权、登船或换场时，由宿主把提交版本交给 [WorldStore](../server/world_store.cpp)。版本变化后的首次持久化要求所有实例已交回写权限，完整快照排入同一条写队列并阻止提前发布。未满足条件时不能退回局部增量。版本只用于进程内排队，重启去重依靠业务回执。
- **完整保存**　`GameHost::save` 要求所有实例空闲。`checkpoint` 允许标出忙碌实例和驻留角色，由存储层保留这些对象上一次已提交的记录。
- **增量保存**　`save_delta` 按变更范围捕获数据，必须合入已有基线。完整存档和增量都保留最大绑定代次 `binding_generation`，事务记录带写入范围。
- **恢复**　[服务端启动](../server/main.cpp)时从数据库组装完整文档，交给 [GameHost::restore](../src/persistence/world_save.cpp) 校验候选世界。严格检查 `schema_version=24`、对象引用、归属和编号，再启用新宿主。重建回执索引时不重放资产效果。重启后从已保存的最大代次继续分配。旧存档不自动迁移或删除。

## 客户端同步与预测

[连接协商](../server/rtc_transport.cpp)通过 WebSocket 校验登录消息、交换 WebRTC 信令。连接建立后，游戏消息按 [FlatBuffers 协议](../network/game.fbs)编码。可靠有序的 `control` 通道传递操作、旅行、资产请求和世界帧。`motion` 无序且不重传，用于可由后续样本覆盖的连续输入和运动更新。队列满时可以丢弃未接受的运动包，扣款或领奖必须走可靠请求并核对回执。

[服务端投影](../server/instance_connections.cpp)按实例汇集在线玩家，按观察者的[兴趣范围](../server/interest.hpp)筛选实体，再附上该玩家的控制状态、请求结果和规则版本。网络视图只覆盖可见信息，不能用于恢复整座世界。

- **可靠帧**　每个连接最多等待一个 `WorldFrame` 的确认。客户端处理后发送 `FrameAck`。换场时重建兴趣集合和地图基线。[帧管理](../server/scene_frames.hpp)记录发送时的代次，即使新旧实例的步号相同，旧确认也不能开启新场景的运动更新。
- **运动更新**　确认当前基线后，地表通过 `Motion` 发送位置、朝向和输入确认。移动确认、可靠命令确认与资产回执各自独立。客户端不能从角色已移动推断交易成功。
- **接收顺序**　[Godot 帧入口](../../../engines/godot/nautilus/project/network/frame.gd)先比较连接内的 `epoch`，再比较同一实例的 `tick`。旅行后重建基线，允许新场景步号更小。旧帧不得覆盖配置、回执或碰撞历史。快速运动包只更新远端角色，不能单独推动本机角色穿过障碍。

### Godot 业务操作与重连

- [业务目录](../server/operations/catalog.cpp)根据当前绑定和已公布的业务状态构造本人的分组选项。无参数的行只展示状态。可执行行包含操作编号、对象和必要的报价或版本，最多八个可无损传输的非负整数。危险或有成本的操作显示确认页。客户端只提交选中的参数，不上报余额、权限、伤害或完成结果。
- [业务中心](../../../engines/godot/nautilus/project/ui/world_operations.gd)与背包共用可靠事务序号。服务端收到 `D` 后等场景交还写权限，用当前绑定重新生成候选项，精确匹配后执行。执行时使用宿主分配的全局流水号。成功与业务拒绝都可按原请求查询。跨域变化随完整检查点保存。团队换场会更新所有受影响的连接。
- 业务目录在宿主收回写权限后采样，服务端只缓存展示字段，不缓存可执行回调。同场景的分组、文案、参数、确认要求、地标和地块全部相同时省略目录，客户端沿用上次结果。切换实例时两端清除目录。星图与地表碰撞各自按版本更新。星球易主不重置本机动作。客户端应用帧成功后才确认，断线重连先核对世界和角色，再按原地址处理未确认事务。加入码改变时需重新登录。

### Godot 本机模拟

权威端和客户端各持有一份状态。Godot 将同一组向量送入协议编码和本机预测，步长取自 C ABI，当前为 20 ms。本机最多领先确认帧 12 步。相同初始状态、规则、可见碰撞体与输入顺序下，逐步核对物理结果和动作状态。远端的未公开输入、动态障碍和命中结果可能造成临时偏差。

| 路径 | 共享计算 | 权威边界与纠正 |
| --- | --- | --- |
| [地表](../../../engines/godot/nautilus/project/simulation/motion_timeline.gd) | [角色预测](../ecs/world/actor_prediction.cpp)复用运动、碰撞和动作系统。按步采样可见环境，推进跳跃、闪避、蓄力、锁定、连招和已知换装 | [角色快照](../src/surface/actor_snapshot.cpp)版本 10 保留分开的按键与松键目标、缓冲和受击状态。按移动、可靠操作、瞄准各自的确认序号裁剪，恢复后重放未确认部分。目标未知时等待确认 |
| [太空、室内、副本](../../../engines/godot/nautilus/project/simulation/cartesian_timeline.gd) | [局部坐标单步](../ecs/world/cartesian_scene.cpp)按米制双精度位姿推进。仅太空允许升降 | 从本人的权威位姿、速度和持续移动方向恢复，重放移动及停止。当前只支持平移和朝向 |
| [战斗表现](../../../engines/godot/nautilus/project/simulation/action_playback.gd) | 本机采样预测动作，远端只在相同动作序号、连段及阶段内插值 | 受击、格挡和伤害只消费权威反馈。事件使用场景时钟，按实例及事件号去重，重放不再触发。物品、生命和奖励仍以服务端为准 |

同一实例改地时更新碰撞与显示几何，保留待确认输入。规则版本变化时以新版本快照重新开始预测。平滑偏移只用于显示，不能回写模拟。即使预测已达步数上限，也按显示时间衰减偏移。平滑追赶每次最多计入 30 毫秒，速度上限为每秒 8 米。新权威帧到达时，沿当前输入方向的显示滞后最多保留 0.25 米，反向和侧向偏移继续平滑消除。[网页端](../../../engines/threejs/nautilus/rtc-session.ts)沿用权威帧和运动更新，本节的预测验收仅覆盖 Godot。

## 配置、资源与工具

[配置工具](../../../tools/config-editor/README.md)通过[管理通道](../server/admin/channel.hpp)提交会话变更。[同步逻辑](../server/live_rules.hpp)只发布已经生效的版本。调试命令由宿主执行，网页不能直接编辑组件或存档数据库。

[配置目录](../config/README.md)中的 UTF-8 YAML 保存规则和对象定义。字段与 C++ 配置结构逐级同名，用中文注释说明含义、单位和约束。[解析器](../rules/definition_catalog.cpp)展开继承，加载时校验稳定 ID 和跨文件引用。模拟使用校验后的数据，存档记录运行进度。原始模型和授权统一放在[全局资源库](../../../assets/README.md)，[表现配置](../config/presentation.yaml)通过资源 ID 关联外观。

```mermaid
flowchart TD
    Pack["随包 YAML"] --> Load["启动时展开继承并校验引用"]
    Load -->|通过| Active["当前会话规则"]
    Load -->|拒绝| Halt["报告加载错误"]
    Web["Web 配置工具"] -->|应用到会话| Stage["宿主空闲时校验候选规则"]
    Stage --> Check{"活动实例、未驻留角色和相关休眠实例都可用？"}
    Check -->|否| Old["保留原规则并返回原因"]
    Check -->|是| Publish["帧边界统一切换版本"]
    Publish --> Active
    Active --> Sync["加入、换场、重连发全量，后续按版本发变更"]
    Web -->|保存到项目| Offline["独立装配校验并检查写入权限"]
    Offline -->|通过| Files["更新项目 YAML"]
    Files -->|重新构建| Pack
```

会话变更与项目保存相互独立。离线校验失败时不写文件。生成参数、结构变化及其他不能立即应用的字段见[配置生效规则](configuration.md)。开发调试与普通游玩共用世界存档。

## 目标架构与实现顺序

### 新玩法的代码落点

先选一个[玩家验收场景](game-design.md#玩家验收场景)，查[业务职责与运行方式](business-modules.md#职责与依赖)。一项操作从配置到恢复要说明以下四个边界。水库施工的跨域示例见[接口调用](business-modules.md#水库施工的接口调用)。

| 边界 | 开发时要确定的内容 | 验收重点 |
| --- | --- | --- |
| 定义与装配 | 按已校验的定义和能力组合选择组件、初值、关联业务编号与所需系统。发布前检查必需能力、引用和互斥条件 | 缺少必需组件时整次创建失败，无可见半成品。调参只更新允许变更的字段，不重置运行进度或隐式改变组件组成 |
| 查询与执行 | 明确系统的时间、读写集和阶段。无批量推进需求的操作直接走业务命令 | 交换容器顺序不改变同一业务顺序的结果。中途退场、切换控制和重复指令不会使对象多推进一次 |
| 休眠与交接 | 分清随角色迁移、留在原场景和可以丢弃重建的状态。目的地先准备候选组件，成功交接后再对外可见 | 失败保留原绑定和写入方。旧地址或代次的命令不能写入新实例。恢复先校验编号与引用，再重建索引、碰撞和查询缓存 |
| 记录与投影 | 所有者提供恢复所需的权威字段。存档不保存指针、行号或临时查询结果。联网按权限投影，预测只操作副本 | 保存失败停止发布受影响结果，恢复后按记录重试。观察者不可见的资产不进入网络帧，预测回放不生成权威业务事实 |

### 实现顺序

执行顺序与结果见[开发路线](roadmap.md)。业务规则和组合按批在 [tests/business/](../tests/business/) 验证，开放范围见[当前可验证的范围](business-modules.md#当前可验证的范围)。G1 按[玩家场景与验收](business-modules.md#玩家场景与验收)核对跨域结果。跨端操作、故障恢复与长期运行分别归入 G2、G3、G4。

### 验收入口

| 要验证的边界 | 现有测试入口 |
| --- | --- |
| G1 八个玩家场景和连续世界 | [场景源码](../tests/scenarios/) · [操作记录与复现命令](roadmap.md#g1-操作与验收记录) |
| 业务规则和跨域提交 | [分模块单测和宿主组合用例](../tests/business/) · [SQLite 共同检查点](../tests/scene_store_test.cpp) |
| ECS 基础契约 | [实体、延迟变更、阶段交接和恢复](../tests/ecs/) · [组件查询](../tests/actor_world_test.cpp) · [时钟与降频](../tests/scheduler_test.cpp) |
| 单实例规则、动作阶段、满包保留待领产物 | [配置](../tests/config_test.cpp) · [角色模拟](../tests/actor_simulation_test.cpp) · [设施](../tests/home_facility_test.cpp) |
| 写权限、换场失败、重连与恢复 | [并行调度](../tests/scene_parallel_test.cpp) · [旅行往返](../tests/travel_roundtrip_test.cpp) · [场景存储](../tests/scene_store_test.cpp) |
| 迟到消息、预测校正、跨端一致性 | [场景消息](../tests/scene_messages_test.cpp) · [运动预测](../tests/motion_prediction_test.cpp) · [联机](../tests/lan_test.py) · [跨客户端](../tests/cross_client_test.py) |

构建与运行方式见[本地验证](../README.md#本地验证)。新增跨域操作还需补测并发冲突、提交前中断、落盘后丢失回复、重启重试和旧代次请求。逐项比较资产总量、归属和回执。性能验证分别测量固定步、场景调度和网络负载，保留命令、环境和实测结果。
