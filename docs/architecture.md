# 总体架构

## 目标与边界

Game Kit 是可复用的游戏逻辑模块库，不是完整游戏引擎。每个模块独立构建和测试，采用明确的状态所有权，优先保证正确性、稳定接口及可测性能。游戏项目选择所需模块并负责组合和具体玩法。

```mermaid
flowchart TD
    G[具体游戏 / 组合层] --> A[引擎适配层：Three.js / 后续其他引擎]
    A --> I[C ABI / WASM 接口：按需实现]
    G --> M[原生 C++ 模块接口]
    I --> M
    M --> C[Character / Inventory / Equipment / Combat / AI / Economy / Production / AccessControl]
    T[YAML 配置] --> C
    C --> S[状态快照 / 事件]
    S --> A
    R[独立美术资源] --> A
```

原生游戏也可直接通过 C++ 接口组合模块。配置加载与验证属于逻辑模块或组合层；实际渲染、动画、音频、UI、输入采集由引擎承担。模型资源不参与权威逻辑计算。

## 模块依赖与状态所有权

箭头表示调用者依赖提供者，依赖均为公开接口或轻量数据契约，而不是访问其他模块内部存储。

```mermaid
flowchart LR
    G[游戏业务] --> L[换装事务]
    G --> T[交易事务]
    L --> C[Character]
    L --> E[Equipment]
    L --> I[Inventory]
    T --> I
    T --> EC[Economy]
    G --> AC[AccessControl]
    G --> Organization[Organization]
    G --> Faction[Faction]
    G --> Spawn[Spawn]
    G --> Significance[Significance]
    G --> Weather[Weather]
    G --> Growth[Growth]
    G --> Placement[Placement]
    G --> Interaction[Interaction]
    G --> Interest[Interest]
    G --> PerceptionMemory[PerceptionMemory]
    G --> Objective[Objective]
    G --> Loot[Loot]
    G --> Territory[Territory]
    G --> Quest[Quest]
    G --> Reservation[Reservation]
    G --> Reputation[Reputation]
    G --> PR[Production]
    G --> B[Combat]
    G --> AI[AI]
    P[Presentation] -. 读取状态 .-> C
    P -. 读取计算结果 .-> G
    P --> R[Assets]
```

| 模块 | 拥有的状态 | 不负责 |
| --- | --- | --- |
| Character | 角色 ID、命名属性、成长、修正项和资源 | 战斗策略、模型实例 |
| Inventory | 物品定义与实例、容器格位与重量、原子库存变更，可选 YAML 加载 | 装备规则、交易定价、合成配方和跨域权限 |
| Equipment | 可配置槽位、唯一占用与修正描述，可选 YAML 加载 | 直接重复保存物品实例或角色最终属性 |
| Combat | 只读规则与无状态攻防计算，可选 YAML 加载 | 候选筛选由 Spatial 提供，宿主通过 Character 提交资源变化 |
| AI | 无状态感知、选敌、评分和决策，可选 YAML 加载 | 宿主提供观测，保存行为记忆并执行意图 |
| Economy | 货币、钱包、整数定价、市场报价、幂等结算与流水，YAML 加载器可选 | 游戏交易权限、生产调度、直接访问其他模块私有存储 |
| [AccessControl](../modules/access_control/docs/design.md) | 资源归属、访问范围、个人授权和修订号 | 身份认证、组织成员关系、设施占用、任务归属和具体资产操作 |
| [Organization](../modules/organization/docs/design.md) | 组织创建、成员邀请、角色变更和领导权转移 | 玩家身份、资产权限和组织专属玩法 |
| [Faction](../modules/faction/docs/design.md) | 有向关系、双向规则和默认态度查询 | 角色归属、目标选择、伤害和声望 |
| [Spawn](../modules/spawn/docs/design.md) | 候选点筛选、加权选择、容量和刷新冷却 | 随机源、地形查询、实体创建和销毁 |
| [Significance](../modules/significance/docs/design.md) | 多观察者距离、分级滞回和更新频率建议 | 空间索引、任务排期和预算执行 |
| [Weather](../modules/weather/docs/design.md) | 按气候、种子和绝对模拟步查询天气与昼夜变化 | 星球时钟、生态倍率和画面表现 |
| [Growth](../modules/growth/docs/design.md) | 分阶段生长、分段倍率、成熟判定和采后再生 | 气候解释、采集发奖和离线时间策略 |
| [Placement](../modules/placement/docs/design.md) | 地形许可、圆形与旋转矩形占地和最小净距 | 空间检索、球面距离、扣费和建造提交 |
| [Interaction](../modules/interaction/docs/design.md) | 指定或自动选择目标，检查触及距离、朝向、可用性和优先级 | 空间搜索、资产权限、物品消耗和具体交互行为 |
| [Interest](../modules/interest/docs/design.md) | 按观察者维护订阅，计算进入、离开与预算内的更新列表 | 空间检索、交战关系、数据编码和网络发送 |
| [PerceptionMemory](../modules/perception_memory/docs/design.md) | 记录最后观测、丢失时刻、共享线索和超时遗忘 | 可见性、友方判定、选敌、搜索路径和移动 |
| [Objective](../modules/objective/docs/design.md) | 管理累计数量和去重发现，判断是否首次完成 | 事件来源、任务状态和奖励发放 |
| [Loot](../modules/loot/docs/design.md) | 根据宿主提供的随机样本、概率和权重计算产出清单 | 随机源、资格判定、背包提交和地面实体 |
| [Territory](../modules/territory/docs/design.md) | 管理归属、认领、转让、释放和争夺进度 | 地形范围、参战者判定、家园和玩家资格 |
| [Quest](../modules/quest/docs/design.md) | 管理任务接取、放弃、完成与重复限制 | 目标计数、对话、奖励交付与存档格式 |
| [Reservation](../modules/reservation/docs/design.md) | 管理限量资源的预约、到期和释放 | 使用许可、任务队列和工位的实际操作 |
| [Reputation](../modules/reputation/docs/design.md) | 按上下限调整数值并根据阈值计算等级 | 静态阵营关系、行为规则和解锁奖励 |
| [Production](../modules/production/docs/design.md) | 配方计算、每个生产单元的活动任务和排期 | 读系统时钟、库存扣料与发放、设施权限及历史审计 |
| Assets | 资源 ID、源文件、授权与导出元数据 | 游戏逻辑状态 |

通用模块彼此无头文件或链接依赖。宿主负责序列化、存档版本和跨域一致性。Nautilus 将生产任务提交放在 Inventory 的 `apply_batch` 提交回调中，材料不足或背包已满时不提交任务。

[组合层](../composition/README.md) 使用公共接口协调换装、交易和回滚。Combat 接收数值输入，返回命中与伤害计算结果。游戏层提交伤害、调度 AI 和运动。UI、资源引用、七槽网络投影和当前游戏需要的属性键均留在通用模块之外。

## 独立运行模块

| 模块 | 通用状态和算法 | Nautilus 保留的业务 |
| --- | --- | --- |
| [Spatial](../modules/spatial/docs/design.md) | 分格、更新、粗筛和精确范围查询 | SceneLayers 图层与编号、障碍物缓存、观察者和场景实体归属 |
| [Simulation](../modules/simulation/docs/design.md) | Clock、due、Budget 和可选的 Executor | 50 Hz、最多追 10 步、场景排他调度、各系统频率和预算计时 |
| [Actor](../modules/actor/docs/design.md) | Runtime、Registry 和 ControllerBinding | 角色资产、动作、重生、AI 记忆和会话分配 |
| [Movement](../modules/movement/docs/design.md) | 空间运算、重力积分、冲量分步与位移限幅 | 跳跃规则、接敌、闪避、位移仲裁与物理回写 |

这四个模块彼此无构建或源码依赖。Spatial 和 Movement 只共用 common 的值类型和数学函数。Actor 和 Simulation 不需要 common。各模块独立测试工程不加载根 CMake、其他玩法模块、yaml-cpp、Jolt 或游戏资源。

## 动作、能力、状态效果、战斗、AI、物理和寻路的组合

| 通用模块 | 状态所有者 | Nautilus 的职责 |
| --- | --- | --- |
| [Action](../modules/action/docs/design.md) | 每个角色的动作组持有时钟、授权标签与缓存 | 提供动作定义和实时标签，校验并扣除资源，提交业务结果 |
| [Ability](../modules/ability/docs/design.md) | `AbilitySet` 管理来源、激活条件、消耗计划、冷却和充能 | 绑定角色与装备，提供标签和余额，协调动作、扣费与效果 |
| [StatusEffect](../modules/status_effect/docs/design.md) | 每个角色独占 `EffectSet`，管理持续效果、周期和标签 | 定义效果规则，提供时间，解释硬直、无敌和霸体 |
| [Combat](../modules/combat/docs/design.md) | 纯计算，规则只读 | 采样接触，提供随机数，处理实际生命变化 |
| [AI](../modules/ai/docs/design.md) | 纯计算，规则只读 | 收集候选、视线和阵营，保存追击记忆并提交命令 |
| [Physics](../modules/physics/docs/design.md) | 每个场景独占一个 `World`，管理碰撞体、刚体角色、接触与回滚 | 选择后端，提供地形、重力策略、运动请求和固定步长 |
| [Navigation](../modules/navigation/docs/design.md) | 每个 `World` 独占寻路工作区，可共享只读导航网格 | 提供地表、角色尺寸与区域规则，决定何时寻路和移动 |

这些模块不互相链接。角色决策、资源扣除、伤害提交和碰撞回写的顺序由游戏编排。单模块快照只恢复该模块负责的状态。构建选项和测量方法见[独立接入](../examples/standalone/README.md)。

## 运行模式

第一阶段：本地控制台 Demo 和原生 C++。第二阶段（有实际模块可演示时）：Three.js + WASM，通过批量状态快照和命令接口连接。多人在线时，权威模拟放在服务端，客户端仅做表现、插值及必要预测。网络协议、分布式架构、Unity/Unreal/Godot 适配均推迟，直到有真实需求。

## 性能设计

先实现可验证的最小正确版本，再通过基准测试决定 SoA、空间索引、多线程、ECS 是否必要。游戏组合层按需采用固定步进，渲染和逻辑频率解耦；Combat 本身没有时间循环。AI 感知、选敌、寻路、避让分别计时；避免逐实体跨语言调用和无界全量两两比较。对比优化必须采用同一输入、硬件、编译配置及随机种子。

## 不在当前范围

完整渲染引擎、自制通用 ECS、插件热加载、分布式世界、完整编辑器、所有引擎同时适配、通用物理引擎。只在多个模块出现可证明的共同需求后抽取 common。

## 目录与构建边界

- `modules/`：通用 C++ 能力及模块自身的原生 demo、测试、基准。
- `composition/` 将多个独立模块装配成可选事务，包含集成测试和基准。
- `games/<game>/`：引擎无关 C++ 游戏业务、公开游戏级 API、配置模板、存档规则和原生测试；不含引擎适配、UI 或模型二进制。
- `assets/`：唯一资源库与 `catalog.yaml`，提供全局资源 ID、原始交换模型、来源、授权和完整性校验。游戏仅在 `templates/presentation.yaml` 中引用全局 ID 与表现尺寸、方向。
- `adapters/<engine>/common/`：可复用的引擎工具；Three.js 下包含模块 JS 绑定、WASM 构建与通用模型加载器。
- `adapters/<engine>/<game>/`：最终游戏的引擎实现、游戏级 WASM/API 适配、渲染、动画、UI、输入、平台存储及引擎回归测试。
- `examples/<module>/threejs/`：模块使用示例与测试，不依赖具体游戏。
- 根 CMake 装配原生库与游戏业务，Web 模式装配 adapters/threejs，由其选择通用与具体游戏目标；.github/workflows 仅负责 CI。

依赖方向：最终游戏适配 → 游戏业务 → 通用模块；最终游戏适配也使用通用引擎能力和统一资源库。games/ 不引用 adapters/，common 不引用任何具体游戏。发布路径仍为 build/web/site，原 /nautilus/、/demo.html 等 URL、存档键不变。

资源发布：`scripts/prepare_assets.py` 将游戏表现引用与全局资源目录解析为运行时 catalog.json；按引用校验并复制 GLB，复用旧缓存。构建工具输出手动下载命令但不执行。无需在浏览器解析 YAML，不新增 YAML 解析依赖。

## 公共输入配置

common/input 定义跨引擎物理键协议；games/<game>/config/input.yaml 定义该游戏动作及默认绑定；adapters/<engine>/common/input 负责键鼠映射、配置持久化和通用设置控件。最终游戏适配将动作转换为现有 C API 命令。游戏业务层不读取客户端键位配置。

## 空间查询与导航能力边界

`common/include/gamekit/spatial` 定义通用几何查询与局部导航契约，`adapters/<engine>/common/spatial` 提供引擎几何查询。Nautilus 保留球面业务坐标及局部方向意图，使用注入的同步 C ABI 提供者。无窗口验证使用游戏参考几何，不依赖引擎。

独立的 `modules/navigation` 使用局部地面网格规划路径。只有 Recast 后端依赖 RecastNavigation，公开接口和其他模块无需该 SDK。宿主负责把路径拐点转换为移动意图。Nautilus 的球面导航仍使用现有局部方向查询。

## Nautilus 共享角色动作与运动模拟

服务器和 Godot 桌面客户端各自持有 `ActorRuntime`，使用同一 C++ `ActorSimulation::step`（50Hz）推进状态效果、动作准入、换装、运动、能力、权威效果屏障和收招。通用模块 `modules/action` 提供时钟与缓冲，`modules/physics` 提供统一物理接口，默认后端为 Jolt；游戏特有规则位于 `games/nautilus`。

- `ActorInputController`：原始输入校验与命令入队；移动、动作及换装请求都进入同一固定步。
- `ActionSystem`：动作准入、标签、时间线、体力、状态与取消规则；不直接执行物理移动。
- `nautilus::step_motion`：统一将普通移动、接敌、动作位移与外力转换为 `MotionContribution`。硬直禁止主动位移，闪避优先于接敌，手动移动取消或抢占接敌；外力可与已准入的普通/动作位移合成，接敌在受力期间暂停。统一坡度修正、预算限制、攻击转向及实际位移反馈；每角色每 tick 仅提交一次 `MotionStep`。
- `ActorWorldQuery`：只读查询目标、敌对关系、位置、遮挡、资源状态和射线距离。选敌、采集准入、瞄准原点与求交规则、发射状态的单次消费由共享核心计算；局部未知事实不得伪造。真实装备、箭矢、伤害与资产提交走权威效果端口。盾牌实际命中仍由权威飞行结算。
- `MovementSystem` 与 `PlanetCollisionScene`：只执行实际位移、重力和碰撞。人形角色禁止使用动物参考移动入口；轻量动物保留明确用途的参考移动器，但击退预算同样复用 `nautilus::step_motion`。
- `ActorSimulationState`：恢复完整本机预测所需的动作与运动状态、装备事实、待处理命令与实例 serial。版本 v4 不兼容旧快照；`rules_revision` 绑定相同 YAML 规则。伤害命中账本、真实库存和服务器私有 AI 不进入客户端模拟。有效段及一次性效果请求由共享核心消费，权威命中账本按动作实例独立保存。
- Godot `motion_timeline.gd`：以整数模拟 tick 排队移动、动作、换装及瞄准，分别消费 `ack`、`reliable_ack`、`aim_ack`。历史世界缓存按权威 tick 保留建筑、资源可用性、可见角色及快速位置样本；重放只读取不晚于该步基线的样本。迟到未确认输入移到最新权威基线之后；规则/星球变化清理旧历史。预测只处理已知局部世界，不执行服务器回滚或猜测隐藏实体。远端播放仅由 `remote_track.gd` 负责，快速位置包不携带完整动作状态。

具体接口、边界及验收方法见 [联机文档](../games/nautilus/docs/lan.md)。

## 战斗反馈边界（Nautilus P1）

游戏业务维护攻击时序、有效命中、硬直冷却、击退意图和结构化命中事件；Combat/Character 仍只负责数值计算和状态提交。Motion Provider 执行实际击退，Godot 通过事件驱动局部顿帧、受击姿势、倒地、镜头偏移、粒子和音效，不修改权威状态。事件队列有界且不进入存档，切换星球或读档重建会清空表现缓存。Three.js 后续补充表现层，不新增引擎依赖。

## P2 武器扫掠与防御

业务在固定步有效窗口调用可选 `nautilus_weapon_sweep` 同步几何提供者，Godot 采样隐藏骨架及武器实际挂点，输出候选接触与世界坐标；不得回调游戏 API，不直接写角色状态。C++ 进行合法距离、视线、存活与每次攻击去重验证，再调用 Combat 外部命中模式和 Character 提交伤害。原生/未适配客户端保留参考单次结算。重击体力、盾牌方向粗筛、反击窗口及武器数值在业务配置；Godot 以盾牌挂点局部盒和冲撞路径执行二次几何检查；拖尾及特效由 Godot 独立维护。

## P3 动作定义与状态切换

Nautilus 通过独立 Action 模块统一动作准入、权威时钟、单槽输入缓冲和取消窗口；具体攻击定义、体力和韧性仍归游戏业务。动作配置只加载一次，攻击开始确定动作及序号，客户端读取状态和动画语义。取消权限遵循配置窗口，切换时清理旧命中记录。Godot 隐藏采样骨架与可见骨架共用动作 ID/动画语义及接触进度，实际碰撞仍经同步接口。完美格挡、反击和霸体由 C++ 结算，表现只消费状态与事件。

### 连击输入与初始主手

动作定义 `buffer_s` 是允许缓存的最大剩余攻击时间，默认等于完整动作时长；自动接敌冻结攻击时钟，缓存随当前动作保留，不独立超时。每次挥击仅保留一次后续输入，实际启动时扣体力；取消、格挡、暂停或死亡清除旧输入。新家园通过 `world.yaml` 的 `starter_main_hand` 指定至少发放一件的主手物品（剑），初始装备默认全部放入背包；读档及旅行恢复原有装备，不自动替换。

### 闪避优先级

Nautilus 的闪身、翻滚与攻击统一使用 Action 的单槽优先级缓冲。业务在固定步开始处理闪避，再处理攻击输入；攻击进度未达到取消阈值时立即打断，达到阈值后等待自然结束。成功启动时清理攻击、目标及缓存。连续闪避只在上一段完成后启动，方向来自请求快照，不复用后续移动输入。Godot 表现不使用旧顿帧覆盖闪避。

### 方向手势与可变跳跃

Godot 输入层通过可注入时间的识别器把双击、长短按和持续按住转换为动作命令/持续标志，不在适配层计算体力、伤害或实际移动。`NAUTILUS_STEP_EVADE` 表示闪身，翻滚仍使用 `NAUTILUS_DODGE_FORWARD`，两者共享单个高优先级缓冲槽，替换攻击缓冲；攻击进度达到 `attack_dodge_cancel_phase` 后等待自然结束。`NAUTILUS_INPUT_JUMP_HELD` 仅在地面累计蓄力时长，释放后提交 `NAUTILUS_JUMP`，按蓄力比例确定起跳初速度；地面起跳后允许一次空中再按（`NAUTILUS_JUMP_PRESS`），立即将径向速度设为 `jump_speed`。竖直积分仍走 Motion Provider。动作执行参数在 world.yaml，识别阈值在 Godot input_behavior.yaml。

## Action v0.1

Nautilus 通过 `ActionGroups<ActorCommand, 2>` 管理全身与换装时钟。攻击、闪身和翻滚共享全身组，换装使用独立组，两个组默认互斥。跳跃使用同一准入策略，落地由运动系统决定。游戏配置提供标签、优先级和动作时序。

### 移动表现叠加

蓄力进度与闪避运动方向属于业务只读快照；Godot 可见玩家通过 SkeletonModifier3D 在基础动画之后叠加准备姿态，不暂停移动循环、不作用于隐藏扫掠骨架。两类闪避业务朝向在球面位移前后做平行传输，翻滚的临时转向只作用于可见模型，不改摄像机或权威朝向。

### 攻击准备阶段

Godot 提交攻击按下/释放两种意图，Nautilus 在全身 Action Timeline 中占用准备阶段，接敌冻结准备时钟，按住时长独立累计。释放保留意图至接敌结束及最短准备窗口，正式攻击继承准备的前摇进度再推进有效命中。现有单槽缓冲协调连击/闪避；未释放的按键状态不是第二条动作队列。伤害和体力只在正式动作中处理。原有直接攻击命令仍用于无需手势的 AI/测试和当前 Three.js 客户端。

### 战斗诊断

Nautilus 在已有选敌、扫掠和结算路径记录固定大小只读诊断计数（不新增空间查询，不改变结果）。Godot F9 启停可见层，绘制和扫掠共用胶囊端点定义；隐藏骨架真实采样仅在开启时记录，几何接触与业务成功结算明确区分。诊断不进存档，不由通用 Action 或 Combat 模块维护。

### 跨骨架动作导入

presentation.yaml 的动画引用明确配置 clips 和 retarget，same_rig 继续严格合并同骨架动作；kaykit_medium_to_ual 以已登记的 23/65 骨骼版本进行离线旋转重定向及垂直骨盆起伏转换，保持目标网格、骨长、比例及原装备挂点，删除水平根运动。Godot 闪身根据权威快照方向选择四向动作，不自行计算位移。

## Nautilus P1 业务层职责拆分

- `Game` 保留会话初始化、固定步调度、输入及跨系统协调，不再拥有库存与钱包管理器。
- `InventorySystem` 协调玩家背包、商店库存、装备目录和物品事务；只开放业务操作、只读查询及存档快照。
- `EconomySystem` 负责商店规则和交易请求，调价时仅替换市场定义。`InventorySystem` 选择背包，通过组合层完成交付。距离和动作准入由 Game 判断。
- `CombatSystem` 独立拥有战斗规则、随机流和有界命中事件；`NpcSystem` 独立拥有 AI 感知规则、目标评分与兔子行为选择。
- `src/systems/` 将移动、战斗、NPC、玩家资产和快照按职责分离；角色位姿、动作时序和 NPC 执行状态仍由 Game 协调，P2 才迁移至共享 Actor Runtime。
- 不改变固定步顺序、C ABI、YAML 字段、资源或存档格式；原生与 WASM 编译同一批业务源文件。

系统测试：`ctest --preset dev -R nautilus.systems`，覆盖资产归属、重生回收、交易、命中事件队列与 AI 评分；全量 `ctest --preset dev` 验证原玩法。原生、Godot 与 WASM 统一引用 `games/nautilus/sources.cmake`。

## Nautilus P2 角色运行时

- `ActorRegistry` 以连续数组持有角色实例，用 ID 到索引的映射解析跨帧目标；重生更换 ID，旧目标和旧命令不再有效。
- `ActorRuntime` 独立拥有球面位姿、运动高度、受击状态和 `ActionGroups`。CharacterManager 继续拥有属性及生命，InventorySystem 继续拥有装备。玩家专属输入、蓄力和武器上下文暂放可选 PlayerState，动物不分配这些容器。
- PlayerController 将 C ABI 输入翻译成 ActorCommand；AIController 生成同结构的攻击和移动意图。执行层使用实例 ID 验证命令，统一运动入口及现有命中结算；野兽前摇、冲撞、收招、眩晕和休眠使用每个角色的 Action Timeline，不再另存 timer。
- 原固定步顺序、公开 ABI、配置与存档格式不变。P2 不引入 ECS，不改变玩家武器动作定义；P3 才将玩家武器能力扩展为其他角色可选能力。角色控制器目前只负责命令转换，AI 目标策略仍由 Game 与 NpcSystem 组合。
- 新增 `nautilus.actor_runtime` 独立测试，覆盖实例隔离、命令身份、动作时钟及重生 ID 失效。

## Nautilus P3 武器能力系统（首版）

- `WeaponSystem` 只读武器能力配置，关联实际装备物品、动作集、射程和投射物参数；伤害属性继续归 Equipment/Character，避免重复数值权威。装备变更由原有原子事务完成，成功后从新穿戴解析能力，不额外保存易失步的注册表。
- `AbilitySystem` 加载动作集、逐招定义与角色自身攻击能力；在加载阶段将入口和连击引用编译为索引，拒绝跨动作集、缺失、重复和循环引用。F8 动作热调参验证成功且玩家动作结束后才整体替换定义；武器、动作集、内生能力在重启时加载。
- `ActorAbilities` 按角色类型、装备实例与动作集索引派生。装备变化后按需重建，热加载成功时清空缓存。AI 换装预览使用独立集合。当前技能未配置冷却和充能，预测与读档复用已有角色和装备数据。
- `AbilityRuntime` 是 ActorRuntime 的可选组件；玩家拥有完整武器执行上下文，野兽使用同一能力解析器、Action Timeline 和命中结算入口，但保留现有冲撞执行策略。普通动物不分配武器上下文。投射物记录发射时装备编号与数值，换装不改变在途箭矢。
- 攻击准入、优先级、取消窗口仍由 `ActionGroups` 和游戏规则协调；移动倍率由动作定义提供。现有轻重击、连击、采集、拉弓与换装默认参数保持不变。
- 公开 C ABI、装备实例和存档结构不变。动作配置升级 v2；不保留旧字段。现阶段装备目录仍为固定编号，Godot/Three.js 表现仍依赖既有映射；配置可重组已有装备能力、共享动作集，但任意新增装备及人形 NPC 全套武器执行未完成。P4 继续处理跨状态层仲裁，不在本阶段引入 GAS/ECS。

## Nautilus P4 分层状态与动作仲裁（首版）

- `StateController` 维护全身动作组和装备组两个独立时钟，并从 ActorRuntime、输入、实际装备和 EffectSet 派生六个标签域。移动不占用动作时钟；生命周期仍按 CharacterManager 的死亡/重生事件及当前休眠态投影，不重复保存 HP。
- ActionRule 在配置加载时将标签编译为位掩码；族规则与逐招约束取并集，按需计算准入。取消窗口仍由既有 Action 模块判定，优先级只用于缓冲竞争。闪避、格挡和跳跃的冲突仲裁统一返回开始、打断、缓存或拒绝。
- 动作授予的效果标签绑定时间线实例序号，结束、取消、复用及死亡时自动失效。状态效果自身计时与动作来源独立，重叠效果取标签并集；无敌阻止伤害，霸体阻止硬直，野兽冲撞韧性提升仍是独立标签，不等同完全霸体。
- `EffectSet` 管理受击硬直、格挡硬直、硬直冷却、定时无敌和霸体。击退与韧性由 `ActorRuntime` 单独保存，动作授予的标签跟随动作时间线。默认普通格挡硬直清理动作与待换装，动物受击暂停原动作时间线；死亡清理所有组及效果后才重生。已完成的装备交易和命中事件不回滚。
- 配置 `action/policies.yaml` v2、`action/groups.yaml`、`status/effects.yaml`、`combat/actions.yaml` v3。新配置保留原默认时序和优先级；本次明确增加普通格挡硬直中断的规则。公开 C ABI、存档结构及底层模块不变。当前不开放攻击与换装同时执行，也不引入上半身动画混合或玩家之外的完整武器能力。
- 新增 `nautilus.state_controller` 测试，覆盖域标签、组互斥、取消/缓存、重叠效果、死亡清理、暂停换装及无效标签。

## Nautilus P5 性能优化（首版）

- 固定步仍为 50Hz；SystemScheduler 以实例 ID 错峰处理兔子非战斗决策（10Hz）与感知（5Hz），追击距离、接敌视线确认、受击、死亡、运动及攻击命中仍逐步处理。追击视线可缓存到下次感知，进入攻击范围立即确认。
- 每个活动实例拥有独立的 CellGrid。地表使用球心米制坐标，其他空间使用局部三维坐标。格内更新精确位置，跨格更新桶归属。移动、战斗、AI、建造与网络订阅共享候选索引，距离与形状由各自规则复核。见[实例内的 Cell 空间索引](../games/nautilus/docs/universe-design.md#实例内的-cell-空间索引)。
- 冷却队列只推进活跃资源，保持原 20ms 精度；天气周期预计算并精确采样，不降频引起光照/成长边界误差。空间候选索引、AI 频率、脏更新、天气缓存和活跃冷却均可通过 `templates/performance.yaml` 关闭做对照。
- Profiler 关闭时不读取时钟；开启时按 update 记录阶段累计、查询候选数量、感知/决策次数、障碍重建及积余/截断毫秒。Godot F7 面板显示最近 240 次非空 update 的逻辑耗时 P95/P99（不是渲染帧时间）；新增 C API 独立诊断结构，不改变现有 ABI 布局。
- Release 基准 `nautilus_performance_benchmark` 使用同 Seed 和 10/50/100/500 NPC，50 步预热、150 步测量，输出参考与优化 CSV；不等同真实 P4 历史测量或 Godot 帧率。CI 执行独立 benchmark。
- P4 障碍回归测试隔离 NPC 战斗干扰并新增角色 ID 不变断言；原足迹、滑动及脱离断言保持不变。实际战斗/重生由原独立测试覆盖。P6/P7 的 LOD、多线程不在本版。

## Nautilus P6 重要性分级与表现预算（首版）

- `SignificanceSystem` 以实例网格查询的最近观察者弧长、距离滞回、实际武器交互范围保护及角色实例锁定确定模拟 LOD0/1/2。全部非待机、硬直、击退、死亡休眠和在途箭矢期间强制完整模拟；相机视野只影响客户端表现，不能关闭战斗。非活跃星球沿用 Universe 原有抽象时间推进（LOD3），本版未增加跨星球 NPC 持久模拟。
- 近端闲置保持 50Hz 移动，决策/感知 5/2Hz；远端闲置默认 10Hz 移动、1/1Hz 决策与感知，累计固定步并保留精确碰撞。升级丢弃尚未执行的闲置位移，避免补偿瞬移。软数量与墙钟预算只延迟远端闲置，到最长延迟强制执行；基准将时间预算关闭以保持确定性。
- Godot `animation_budget.gd` 按镜头距离、视锥、动作/反应及锁定独立分级；LOD0 原引擎更新，LOD1/2 30/10Hz 手动采样，LOD3 暂停离屏骨骼。关键动作立即提升；玩家、隐藏武器/盾牌骨骼不进入表现预算。没有替换网格 LOD 或引入 MultiMesh。
- F7 加入模拟与动画分级数量、远端执行/推迟、手动采样耗时；新 C API 为独立结构，既有 ABI 和存档不变。动画配置与模拟阈值同在 `templates/lod.yaml`，重启加载。
- 基准输出 reference/P5/P6 三档及 10/50/100/500 NPC 的原生固定步统计，不代表 Godot 渲染性能。恢复 P5 追击每步视线检查，原 `combat_feedback` 遮挡测试保持不变。

## Nautilus P7 数据交互与渲染优化（首版）

- 保留 ActorRegistry 的权威 AoS；在 Godot 帧传输边界使用按列 PackedInt64/Int32/Float32/Vector3Array，正常画面只构造玩家字典，F9 与重建保留完整快照。C ABI 的 actor 结构及保存格式不变，Bridge 复用原生读缓冲，脚本不持有原生指针。资源冷却的表现快照仅提供 0/1，完整快照仍提供精确秒数。
- InventorySystem 成功事务更新版本号；只读视图按版本、金币和角色实例 ID 缓存，客户端背包只在版本变化、打开面板、读档/旅行后刷新。正常保存玩家不再生成所有 NPC 快照。闲置角色根变换、未变化资源缩放、已存在建筑姿态减少重复提交。
- Godot 静态景物按网格资源、材质、阴影及空间块分组 MultiMesh；复杂节点、特殊材质覆盖与蒙皮动画回退原模型，动态采集点与建筑保留节点。地标缩放保持原变换，远端静态块降低阴影，复用导入网格 LOD 偏置（不生成新网格）。箭矢与冲击粒子/音频节点池可配置空闲上限，旅行/读档清除旧表现节点。
- `render_performance.yaml` 提供独立表现开关；F7 细分跨语言快照、HUD、场景/角色更新、动画手动采样、draw calls、视口渲染 CPU/GPU 计时及批处理/对象池数量。渲染计时在诊断开启时采样，指标重叠不可简单相加，headless 无 GPU 值。
- P6 CI 38/38 原生测试与 WASM 冒烟通过；500 NPC 平均原生固定步约 0.0159ms，暂不将 Job System/主业务 SoA 引入热循环。新增库存版本测试和 Godot 紧凑快照/合批/池验证。原生 `--stress` 使用 100/500/1000/2000 NPC、同 Seed 移动玩家，不冒充密集战斗或 GPU 压测。是否进一步改造由真实渲染和密集战斗剖析决定。

## R1 Nautilus 业务执行边界

- SpatialSystem 管理派生索引、障碍缓存、水平/垂直 Motion Provider；只接收明确的角色/资源/建筑数据，不拥有第二份权威位置。MovementSystem 接收角色命令，通过 SpatialSystem 更新位姿及索引，向 ActionSystem 查询状态和消耗体力，不复制动作时间计算。
- ActionSystem 独立持有动作策略、状态效果规则，管理玩家动作的准入、时序、缓存、蓄力、闪避和取消，输出只读动作快照。CombatExecutor 持有投射物、几何回调和扫掠暂存，提供目标和射线查询、提交命中与投射物效果，复用原 CombatSystem 规则、随机流和事件。
- NpcSystem 持有 LOD 计数、软预算、AI 规则，执行感知和决策、NPC 行为推进。NpcStep 仅包含该步必要引用及只读世界信息，命中、消息与重生通过显式端口提交。Game 负责组装 ActionEffects/CombatEffects/NpcEffects，路由世界交互命令，维持原有同步执行顺序。端口不暴露 Game 类型和任意内部字段。
- 状态仍按 ActorRuntime/Character/Inventory 的原所有权存放，动作和战斗执行之间保留明确的同步协作，不改变存档、C ABI、YAML、玩法或固定步配置。Home/生态/存档的世界数据仍由 Game 维护；后续仅在确有需要时独立抽取。新增无 Game 头的 nautilus.system_boundaries 测试，其他回归测试继续检查完整会话行为。

## R2 Nautilus 角色级战斗执行

- `ActorCommand.actor_id / locked_id` 为攻击者和目标的实例 ID；CharacterManager 的 faction 是关系权威，默认 settlers（玩家）、wildlife（动物）、raiders（预留敌对人形）。同阵营、neutral 和未知阵营不互伤。动物仍保持原有觅食/追击策略，不改变默认场景内容。
- ActionSystem 通过 `request_attack` 解析实际穿戴装备或自身能力；玩家按键准备、释放与 NPC 指令共享 `start_weapon_attack`、体力消耗、ActionRule、连击缓存与动作定义。CombatExecutor 按 ActorRuntime 执行选敌、接敌、前摇、命中和收招；野兽冲撞的阶段推进也移入该执行器，AI 只提交意图。角色身上的 CombatState 按需分配，普通动物不分配武器上下文。
- InventorySystem 为武装 NPC 使用独立真实物品容器与 EquipmentManager 实例绑定，属性修正仍由 CharacterManager 提供。NPC 初始发放支持空槽装备；释放/重生回收绑定。玩家背包、快捷栏、存档格式不变，完整物品实例目录和 NPC 持久化仍属于后续阶段。
- 投射物记录发射者实例 ID、装备与发射时数值，重生清除旧实例的箭矢，迭代中延迟删除；NPC 弓箭使用真实飞行，当前玩家网页的单次参考路径保持原样。NPC 近战使用数值参考命中；Godot 隐藏武器扫掠/盾面采样仍为玩家专属，新增人形敌人时需接入角色级表现及几何提供者。阵营规则当前为业务代码内显式关系，后续按玩法需求配置化。
- 新增 `nautilus.shared_combat` 独立集成场景：同动作定义、独立装备属性、体力、前摇、连击、NPC 对 NPC 剑与弓、野兽反击 NPC、友方拒绝、过期 ID。测试不新增默认游戏怪物或美术资源。R3 物品实例目录、R4 统一所有动作组生命周期仍未完成。

## R3 装备目录、实例引用与表现解耦

- `templates/equipment/catalog.yaml` 声明装备定义 ID、物品/装备模板文件、表现 ID、图标、几何模板和初始发放规则。运行时索引由目录生成，WeaponSystem 使用动态表，不以固定枚举或位掩码决定能力。原有枚举与位掩码仅保留为已有原生诊断投影，不是装备权威或持久化格式。
- InventoryManager 持有实物，EquipmentManager 独占穿戴关系。InventorySystem 按装备目录将槽位记录投影为游戏编号，同定义装备可拥有多件。快捷栏、待换装和重生恢复按具体物品实例 ID；读档/旅行在候选 Game 中根据存档实例引用建立新运行时 ID 映射，保持绑定对应关系，不承诺运行时数字 ID 跨会话不变。
- 宇宙存档升级 schema_version 4：equipped 与 stacks 记录定义 ID、实际槽位及保存实例 ID；quickslots 引用保存实例 ID。旧版 schema 3 不迁移，遵守开发期不兼容规则。读取顺序无关，不再限制 32 件装备定义。
- 新 C API gear_info / equipped_gears / instance_quickbar；Godot 与 Three.js 根据目录的表现 ID、武器能力及几何模板显示，不再按固定武器编号选模型或判定弓箭。可复用现有表现/动作集，或新增 gear_visual.yaml 条目与几何参数。新机制/新动作类别仍需要实现相应能力执行器。
- 新增 `nautilus.dynamic_gear` 使用仅配置新增的 25 种武器（跨过 32 位），验证同定义两实例、快捷栏、属性、动作、目录重排、保存/恢复及旅行。保持核心通用模块不改。

## R2.1 统一角色战斗能力与调度

- 武器角色的控制组件不表示玩家身份。ActorInputController 统一意图校验；ActionSystem 的准入、蓄力、轻重击、缓冲、取消、闪避、跳跃、格挡、体力与换装均以 ActorRuntime 为参数。玩家专属公开接口仅转发。NpcSystem 在动作阶段前收集 AI 意图，所有具备战斗控制组件的角色使用同一 50Hz 执行循环，动物自身能力仍为独立能力策略。
- 装备切换在 ActionSystem 同一 equipment 时间线中点提交具体实例，InventorySystem 对玩家与 NPC 执行同一装备事务；NPC 重生保留备用物品和装备实例。投射物统一真实飞行，显式瞄准射线与目标 ID 只是输入方式。
- 人形的韧性、硬直和击退不依赖是否为玩家。玩家即时重生、UI/镜头和世界互动仍为游戏角色职责。武器及盾牌几何回调携带攻击者/防御者实例与实际装备，所有武器角色均使用同一已注册提供者；无提供者时均使用原生参考判定。回调失败不退回隔空命中。
- `nautilus_get_combat_actors` 仅返回具备战斗组件的角色紧凑帧；Godot 可见同型人形共用动画选择与姿态修饰逻辑，独立隐藏采样器同步服务所有攻击者；Three.js 读取相同角色帧与箭矢。默认出生保持原样，可通过 actors.yaml 启用示例战斗；本版不实现其他骨骼类型或多人同步。

## R2.2 统一角色级武器几何和动画

业务层 `CombatGeometry` 加载唯一的 `templates/combat/geometry.yaml`，`CombatExecutor` 负责米制刀刃/目标胶囊/盾盒接触与箭矢首次接触。同步 `nautilus_pose_sampler` 只返回实际骨骼挂点变换，不接受引擎的命中或伤害结果。Godot 和 Three.js 正常运行均注册此提供者；无骨骼原生测试保留明确参考路径，已注册采样失败不得回退。统一帧携带攻击采样相位、格挡相位、序号和世界根位置，玩家和 NPC 使用同一表现路径。采样骨架按身体类型复用、非可见实例；装备几何配置可复用或新增，禁止未配置的盾牌、刀刃或发射挂点进入游戏。F9 使用权威胶囊和实际挂点轨迹，非战斗特效与镜头仍由各适配器独立负责。当前人形武器模型共享一个骨架类型；其他骨架类型需实现相应采样绑定，跨引擎浮点和导入差异需集成验证。
