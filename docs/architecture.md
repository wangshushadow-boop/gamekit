# 总体架构

## 目标与边界

Game Kit 是可复用的游戏逻辑模块库，不是完整游戏引擎。每个模块独立构建和测试，采用明确的状态所有权，优先保证正确性、稳定接口及可测性能。游戏项目选择所需模块并负责组合和具体玩法。

```mermaid
flowchart TD
    A[引擎适配层 Godot / Three.js] --> I[游戏 C ABI / 网络协议]
    I --> G[Nautilus 游戏业务]
    G --> W[场景与角色世界]
    W --> E[组件与系统]
    W --> R[游戏规则]
    R --> T[YAML 模板]
    E --> M[通用 C++ 模块接口]
    R --> M
    A --> S[全局美术资源]
    D[独立模块示例] --> B[模块 C ABI / WASM]
    B --> M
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
| [AccessControl](../modules/community/access_control/docs/design.md) | 资源归属、访问范围、个人授权和修订号 | 身份认证、组织成员关系、设施占用、任务归属和具体资产操作 |
| [Organization](../modules/community/organization/docs/design.md) | 组织创建、成员邀请、角色变更和领导权转移 | 玩家身份、资产权限和组织专属玩法 |
| [Faction](../modules/community/faction/docs/design.md) | 有向关系、双向规则和默认态度查询 | 角色归属、目标选择、伤害和声望 |
| [Spawn](../modules/runtime/spawn/docs/design.md) | 候选点筛选、加权选择、容量和刷新冷却 | 随机源、地形查询、实体创建和销毁 |
| [Significance](../modules/runtime/significance/docs/design.md) | 多观察者距离、分级滞回和更新频率建议 | 空间索引、任务排期和预算执行 |
| [Weather](../modules/world/weather/docs/design.md) | 按气候、种子和绝对模拟步查询天气与昼夜变化 | 星球时钟、生态倍率和画面表现 |
| [Growth](../modules/world/growth/docs/design.md) | 分阶段生长、分段倍率、成熟判定和采后再生 | 气候解释、采集发奖和离线时间策略 |
| [Placement](../modules/industry/placement/docs/design.md) | 地形许可、圆形与旋转矩形占地和最小净距 | 空间检索、球面距离、扣费和建造提交 |
| [Interaction](../modules/behavior/interaction/docs/design.md) | 指定或自动选择目标，检查触及距离、朝向、可用性和优先级 | 空间搜索、资产权限、物品消耗和具体交互行为 |
| [Interest](../modules/runtime/interest/docs/design.md) | 按观察者维护订阅，计算进入、离开与预算内的更新列表 | 空间检索、交战关系、数据编码和网络发送 |
| [PerceptionMemory](../modules/behavior/perception_memory/docs/design.md) | 记录最后观测、丢失时刻、共享线索和超时遗忘 | 可见性、友方判定、选敌、搜索路径和移动 |
| [Objective](../modules/activities/objective/docs/design.md) | 管理累计数量和去重发现，判断是否首次完成 | 事件来源、任务状态和奖励发放 |
| [Loot](../modules/items/loot/docs/design.md) | 根据宿主提供的随机样本、概率和权重计算产出清单 | 随机源、资格判定、背包提交和地面实体 |
| [Territory](../modules/community/territory/docs/design.md) | 管理归属、认领、转让、释放和争夺进度 | 地形范围、参战者判定、家园和玩家资格 |
| [Quest](../modules/activities/quest/docs/design.md) | 管理任务接取、放弃、完成与重复限制 | 目标计数、对话、奖励交付与存档格式 |
| [Reservation](../modules/runtime/reservation/docs/design.md) | 管理限量资源的预约、到期和释放 | 使用许可、任务队列和工位的实际操作 |
| [Reputation](../modules/community/reputation/docs/design.md) | 按上下限调整数值并根据阈值计算等级 | 静态阵营关系、行为规则和解锁奖励 |
| [Production](../modules/industry/production/docs/design.md) | 配方计算、每个生产单元的活动任务和排期 | 读系统时钟、库存扣料与发放、设施权限及历史审计 |
| Assets | 资源 ID、源文件、授权与导出元数据 | 游戏逻辑状态 |

通用模块彼此无头文件或链接依赖。宿主负责序列化、存档版本和跨域一致性。Nautilus 将生产任务提交放在 Inventory 的 `apply_batch` 提交回调中，材料不足或背包已满时不提交任务。

[组合层](../modules/integration/README.md) 使用公共接口协调换装、交易和回滚。Combat 接收数值输入，返回命中与伤害计算结果。游戏层提交伤害、调度 AI 和运动。UI、资源引用、七槽网络投影和当前游戏需要的属性键均留在通用模块之外。

## 独立运行模块

| 模块 | 通用状态和算法 | Nautilus 保留的业务 |
| --- | --- | --- |
| [Spatial](../modules/motion/spatial/docs/design.md) | 分格、更新、粗筛和精确范围查询 | SceneLayers 图层与编号、障碍物缓存、观察者和场景实体归属 |
| [Simulation](../modules/runtime/simulation/docs/design.md) | Clock、due、Budget 和可选的 Executor | 50 Hz、最多追 10 步、场景排他调度、各系统频率和预算计时 |
| [Actor](../modules/runtime/actor/docs/design.md) | Runtime、Registry 和 ControllerBinding | 角色资产、动作、重生、AI 记忆和会话分配 |
| [Movement](../modules/motion/movement/docs/design.md) | 空间运算、重力积分、冲量分步与位移限幅 | 跳跃规则、接敌、闪避、位移仲裁与物理回写 |

这四个模块彼此无构建或源码依赖。Spatial 和 Movement 只共用 common 的值类型和数学函数。Actor 和 Simulation 不需要 common。各模块独立测试工程不加载根 CMake、其他玩法模块、yaml-cpp、Jolt 或游戏资源。

## 动作、能力、状态效果、战斗、AI、物理和寻路的组合

| 通用模块 | 状态所有者 | Nautilus 的职责 |
| --- | --- | --- |
| [Action](../modules/battle/action/docs/design.md) | 每个角色的动作组持有时钟、授权标签与缓存 | 提供动作定义和实时标签，校验并扣除资源，提交业务结果 |
| [Ability](../modules/battle/ability/docs/design.md) | `AbilitySet` 管理来源、激活条件、消耗计划、冷却和充能 | 绑定角色与装备，提供标签和余额，协调动作、扣费与效果 |
| [StatusEffect](../modules/battle/status_effect/docs/design.md) | 每个角色独占 `EffectSet`，管理持续效果、周期和标签 | 定义效果规则，提供时间，解释硬直、无敌和霸体 |
| [Combat](../modules/battle/combat/docs/design.md) | 纯计算，规则只读 | 采样接触，提供随机数，处理实际生命变化 |
| [AI](../modules/behavior/ai/docs/design.md) | 纯计算，规则只读 | 收集候选、视线和阵营，保存追击记忆并提交命令 |
| [Physics](../modules/motion/physics/docs/design.md) | 每个场景独占一个 `World`，管理碰撞体、刚体角色、接触与回滚 | 选择后端，提供地形、重力策略、运动请求和固定步长 |
| [Navigation](../modules/motion/navigation/docs/design.md) | 每个 `World` 独占寻路工作区，可共享只读导航网格 | 提供地表、角色尺寸与区域规则，决定何时寻路和移动 |

这些模块不互相链接。角色决策、资源扣除、伤害提交和碰撞回写的顺序由游戏编排。单模块快照只恢复该模块负责的状态。构建选项和测量方法见[独立接入](../tests/standalone/README.md)。

## 运行模式

通用模块可独立运行原生示例和测试，部分模块通过 WASM 提供网页演示。Nautilus 使用 C++ 服务端运行权威模拟，Godot 桌面端和 Three.js 网页端通过联机协议提交请求并接收快照。客户端负责输入、表现、插值和必要的预测。

## 性能设计

先实现可验证的最小正确版本，再通过基准测试决定 SoA、空间索引、多线程、ECS 是否必要。游戏组合层按需采用固定步进，渲染和逻辑频率解耦；Combat 本身没有时间循环。AI 感知、选敌、寻路、避让分别计时；避免逐实体跨语言调用和无界全量两两比较。对比优化必须采用同一输入、硬件、编译配置及随机种子。

## 不在当前范围

完整渲染引擎、自制通用 ECS、插件热加载、分布式世界、完整编辑器、所有引擎同时适配、通用物理引擎。只在多个模块出现可证明的共同需求后抽取 common。

## 目录与构建边界

- [通用模块](../modules/README.md)按 `modules/<分类>/<模块名>/` 存放。每个模块自带原生示例、测试与基准，分类只用于组织源码。同一分类内的模块也遵守独立依赖边界。
- [事务组合层](../modules/integration/README.md)位于 `modules/integration/`，通过基础模块的公开接口协调换装和交易。在 `modules/` 内只有这一层可以组合多个基础模块，基础模块不能反向依赖它。
- `games/<game>/`：引擎无关 C++ 游戏业务、公开游戏级 API、配置模板、存档规则和原生测试；不含引擎适配、UI 或模型二进制。
- `assets/`：唯一资源库与 `catalog.yaml`，提供全局资源 ID、原始交换模型、来源、授权和完整性校验。游戏仅在 `templates/presentation.yaml` 中引用全局 ID 与表现尺寸、方向。
- `engines/<engine>/common/`：可复用的引擎工具；Three.js 下包含模块 JS 绑定、WASM 构建与通用模型加载器。
- `engines/<engine>/<game>/`：最终游戏的引擎实现、游戏级 WASM/API 适配、渲染、动画、UI、输入、平台存储及引擎回归测试。
- [Three.js 示例](../engines/threejs/examples/README.md)由 `engines/threejs/examples/` 发布，通用 WASM 与浏览器测试位于 `engines/threejs/tests/`。
- [仓库级测试](../tests/README.md)包括独立接入、事务集成和压力测试。业务用例保留在游戏内，模块自身的测试保留在模块内。
- 根 CMake 装配原生库与游戏业务，Web 模式装配 engines/threejs，由其选择通用与具体游戏目标；.github/workflows 仅负责 CI。

依赖方向：最终游戏适配 → 游戏业务 → 通用模块；最终游戏适配也使用通用引擎能力和统一资源库。games/ 不引用 engines/，common 不引用任何具体游戏。发布路径仍为 build/web/site，原 /nautilus/、/demo.html 等 URL、存档键不变。

资源发布：`scripts/prepare_assets.py` 将游戏表现引用与全局资源目录解析为运行时 catalog.json；按引用校验并复制 GLB，复用旧缓存。构建工具输出手动下载命令但不执行。无需在浏览器解析 YAML，不新增 YAML 解析依赖。

## 公共输入配置

[输入约定](../common/input/README.md)定义跨引擎物理键协议。游戏定义动作及默认绑定，`engines/<engine>/common/input/` 负责键鼠映射、配置持久化和通用设置控件。最终游戏适配将动作转换为现有 C API 命令。游戏业务层不读取客户端键位配置。

## 空间查询与导航能力边界

`modules/motion/spatial/include/gamekit/spatial` 定义通用几何查询与局部导航契约，具体场景提供几何查询。Nautilus 保留球面业务坐标及局部方向意图。无窗口验证使用游戏参考几何，不依赖引擎。

独立的 `modules/motion/navigation` 使用局部地面网格规划路径。只有 Recast 后端依赖 RecastNavigation，公开接口和其他模块无需该 SDK。宿主负责把路径拐点转换为移动意图。Nautilus 的球面导航仍使用现有局部方向查询。

## Nautilus 的组合方式

[游戏设计与模块分工](../games/nautilus/docs/business-modules.md)记录具体玩法及候选能力。这里说明已实现的调用方向。各系统的配置、测试与操作步骤由对应游戏文档维护。

### 世界、场景与资产

- `GameHost` 协调世界目录、角色驻留、组织及全局时钟。每个活动实例独占模拟状态。宿主按场景交接写入权，旅行通过值快照移交角色。详见[宇宙与场景](../games/nautilus/docs/README.md#身份驻留与旅行)。
- 每个活动实例拥有独立的 [Cell 空间索引](../games/nautilus/src/spatial/)。移动、战斗、AI、建设与网络订阅共享候选查询，分别按自身规则复核。
- 游戏组合层通过公开接口协调 Inventory、Equipment、Economy 和 Production。星球归属、组织成员和建筑授权分别由 Territory、Organization 和 AccessControl 管理。服务端为资产变更保存事务结果，跨场景操作验证原驻留关系。

### Nautilus 业务层 ECS

- `ActorWorld` 基于通用 Actor 模块的连续注册表扩展组件查询。场景内的角色 ID、控制权和槽位映射只维护一份。`modules/` 无需了解 Nautilus 的组件类型和调度顺序。
- `ActorRuntime` 是一个角色的组件行。运动、行为、调度、AI、动作和受击状态随行存储，输入和能力按需分配。角色持久数据归 `CharacterDomain` 管理。
- 玩家和 AI 使用同一套 `ActorCommand`。`ActorSimulation` 逐阶段处理组件，权威场景和本地预测共享执行逻辑。预测只推进指定角色。
- 游戏专属查询的代价是新增组件时需要显式声明其存储与选择条件。场景装配和角色生命周期见 [Nautilus 业务架构](../games/nautilus/docs/README.md#现有调用关系)。

### 角色动作与运动

服务端和 Godot 桌面客户端分别持有模拟状态，使用同一 C++ 固定步。通用 Action 提供时钟、动作组与输入缓冲，Ability 负责激活条件和消耗计划，Combat 计算战斗数值。Nautilus 选择能力来源、执行接触判定并提交实际效果。

- `ActorInputController` 校验意图并排队。`ActionSystem` 处理互斥、取消、蓄力、换装和动作时序。动作定义、角色状态与效果由[业务系统](../games/nautilus/ecs/systems/action/)组合。
- `step_motion` 仲裁普通移动、接敌、闪避、动作位移与外力。硬直阻止主动位移，手动移动可取消接敌，外力可与已准入的位移合成。每个角色每步最多提交一次运动请求。
- `ActorWorldQuery` 提供目标、敌对、遮挡、资源及射线事实。地表适配器解释径向重力、坡度、支撑和碰撞，底层使用[物理接口](../modules/motion/physics/README.md)。动作规则不依赖某个物理后端。
- 客户端只根据可见事实预测本机角色。服务器维护命中记录、真实资产和私有 AI 状态。输入确认、快照恢复与重放见[输入、预测与战斗](../games/nautilus/docs/README.md#输入预测与战斗)。

### 表现与测量

- 命中事件驱动客户端的受击姿势、镜头、粒子与音效。骨架采样提供变换，命中与伤害由 C++ 计算。模型引用见[表现配置](../games/nautilus/config/presentation.yaml)。
- 模拟重要性、网络订阅与动画预算分别控制。Significance 建议更新频率，Interest 维护收发对象，客户端按镜头和动作安排动画采样。性能开关不能改变资产归属或判定权限。
- [固定步基准](../games/nautilus/README.md#本地验证)、[多场景压测](../games/nautilus/tests/scene_stress.cpp)、[网络压测](../games/nautilus/tests/rtc_stress.py)和引擎帧率测量分别报告。保留测试环境、构建参数、负载和命令，避免把一项结果用作另一项的容量承诺。
