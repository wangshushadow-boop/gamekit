# 总体架构

## 目标与边界

Game Kit 是可复用的游戏逻辑模块库，不是完整游戏引擎。每个模块独立构建和测试，采用明确的状态所有权，优先保证正确性、稳定接口及可测性能。游戏项目选择所需模块并负责组合和具体玩法。

```mermaid
flowchart TD
    G[具体游戏 / 组合层] --> A[引擎适配层：Three.js / 后续其他引擎]
    A --> I[C ABI / WASM 接口：按需实现]
    G --> M[原生 C++ 模块接口]
    I --> M
    M --> C[Character / Inventory / Equipment / Combat / AI / Economy]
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
    E[Equipment] --> C[Character]
    E --> I[Inventory]
    G[游戏业务 / 组合层] --> B[Combat]
    G --> C
    G --> E
    G --> AI[AI]
    EC[Economy] --> I
    P[Presentation] -. 读取状态 .-> C
    P -. 读取计算结果 .-> G
    P --> R[Assets]
```

| 模块 | 拥有的状态 | 不负责 |
| --- | --- | --- |
| Character | 角色 ID、基础属性、修正项、生命值、状态 | 战斗策略、模型实例 |
| Inventory | 物品定义与实例、容器、物品归属 | 装备规则、交易定价 |
| Equipment | 槽位映射、装备规则、耐久状态的规则 | 直接重复保存物品实例或角色最终属性 |
| Combat | 不可变规则配置；无运行时角色状态 | 战斗流程、时钟、状态写入，由游戏业务负责 |
| AI | 不可变规则配置；无运行时角色状态 | 行为状态机、导航执行、角色状态写入，由业务负责 |
| Economy | 货币、钱包、报价、交易流水 | 游戏交易权限、生产调度、直接访问其他模块私有存储 |
| Assets | 资源 ID、源文件、授权与导出元数据 | 游戏逻辑状态 |

装备与背包通过原子式操作维护物品的唯一归属；装备发出或提交带来源标识的属性修正，角色模块计算最终属性。Combat 接收数值输入、返回命中与伤害等计算结果；游戏组合层通过角色公开操作提交伤害，并调度 AI 与移动接口。跨模块事务由组合层发起，Equipment/Economy 使用 Inventory 的公开原子操作协调状态，任何失败必须无部分副作用或可回滚。具体游戏的数值和平衡规则放在模板或游戏项目，而非固定写入通用库。

## 运行模式

第一阶段：本地控制台 Demo 和原生 C++。第二阶段（有实际模块可演示时）：Three.js + WASM，通过批量状态快照和命令接口连接。多人在线时，权威模拟放在服务端，客户端仅做表现、插值及必要预测。网络协议、分布式架构、Unity/Unreal/Godot 适配均推迟，直到有真实需求。

## 性能设计

先实现可验证的最小正确版本，再通过基准测试决定 SoA、空间索引、多线程、ECS 是否必要。游戏组合层按需采用固定步进，渲染和逻辑频率解耦；Combat 本身没有时间循环。AI 感知、选敌、寻路、避让分别计时；避免逐实体跨语言调用和无界全量两两比较。对比优化必须采用同一输入、硬件、编译配置及随机种子。

## 不在当前范围

完整渲染引擎、自制通用 ECS、插件热加载、分布式世界、完整编辑器、所有引擎同时适配、通用物理引擎。只在多个模块出现可证明的共同需求后抽取 common。

## 目录与构建边界

- `modules/`：通用 C++ 能力及模块自身的原生 demo、测试、基准。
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

common/include/gamekit/spatial 定义通用几何查询与局部导航契约，不实现物理或寻路；adapters/<engine>/common/spatial 提供引擎几何查询。Nautilus 保留球面业务坐标及局部方向意图，使用注入的同步 C ABI 提供者。无窗口验证使用游戏参考几何，不依赖引擎。首版不是全局路径规划系统，避免为球形世界提前引入平面 NavMesh。

## 引擎运动执行器（第一阶段）

`common/include/gamekit/spatial/types.h` 定义同步球面和径向运动提供者，游戏级 C ABI 注册；Godot 由 `adapters/godot/common/spatial/surface_motion.hpp` 执行实际移动、阻挡、滑动、局部绕障及跳跃积分。C++ 游戏层保留动作许可、速度、朝向意图、翻滚期望距离、球面业务坐标、存档和只读实际位姿镜像；不得在已注册提供者时再次积分。AI 可达性探测仍为只读几何查询。旅行和读档后继续使用同一提供者，出生/传送由游戏规则决定初始位置。Three.js 通过 WASM 注册 `adapters/threejs/common/spatial/surface-motion.mjs`，使用 Vector3/Line3 执行同一运动契约。原生无窗口使用原有参考执行器。当前两端实现基于各自向量与几何查询的球面足迹运动；Godot，尚未使用 CharacterBody3D、PhysicsServer3D 或动画 Root Motion 直接驱动。真实地形物理与客户端状态所有权迁移需独立验收，不能视为已完成。

## 战斗反馈边界（Nautilus P1）

游戏业务维护攻击时序、有效命中、硬直冷却、击退意图和结构化命中事件；Combat/Character 仍只负责数值计算和状态提交。Motion Provider 执行实际击退，Godot 通过事件驱动局部顿帧、受击姿势、倒地、镜头偏移、粒子和音效，不修改权威状态。事件队列有界且不进入存档，切换星球或读档重建会清空表现缓存。Three.js 后续补充表现层，不新增引擎依赖。

## P2 武器扫掠与防御

业务在固定步有效窗口调用可选 `nautilus_weapon_sweep` 同步几何提供者，Godot 采样隐藏骨架及武器实际挂点，输出候选接触与世界坐标；不得回调游戏 API，不直接写角色状态。C++ 进行合法距离、视线、存活与每次攻击去重验证，再调用 Combat 外部命中模式和 Character 提交伤害。原生/未适配客户端保留参考单次结算。重击体力、盾牌方向粗筛、反击窗口及武器数值在业务配置；Godot 以盾牌挂点局部盒和冲撞路径执行二次几何检查；拖尾及特效由 Godot 独立维护。

## P3 动作定义与状态切换

Nautilus 通过独立 Action 模块统一动作准入、权威时钟、单槽输入缓冲和取消窗口；具体攻击定义、体力和韧性仍归游戏业务。动作配置只加载一次，攻击开始确定动作及序号，客户端读取状态和动画语义。取消权限遵循配置窗口，切换时清理旧命中记录。Godot 隐藏采样骨架与可见骨架共用动作 ID/动画语义及接触进度，实际碰撞仍经同步接口。完美格挡、反击和霸体由 C++ 结算，表现只消费状态与事件。

### 连击输入与初始主手

动作定义 `buffer_s` 是允许缓存的最大剩余攻击时间，默认等于完整动作时长；自动接敌冻结攻击时钟，缓存随当前动作保留，不独立超时。每次挥击仅保留一次后续输入，实际启动时扣体力；取消、格挡、暂停或死亡清除旧输入。新家园通过 `world.yaml` 的 `starter_main_hand` 配置默认主手（剑），已存在的装备实例直接穿戴，普通工具回背包；读档及旅行恢复原有装备，不自动替换。

### 闪避优先级

Nautilus 的闪身、翻滚与攻击统一使用 Action 的单槽优先级缓冲。业务在固定步开始处理闪避，再处理攻击输入；攻击进度未达到取消阈值时立即打断，达到阈值后等待自然结束。成功启动时清理攻击、目标及缓存。连续闪避只在上一段完成后启动，方向来自请求快照，不复用后续移动输入。Godot 表现不使用旧顿帧覆盖闪避。

### 方向手势与可变跳跃

Godot 输入层通过可注入时间的识别器把双击、长短按和持续按住转换为动作命令/持续标志，不在适配层计算体力、伤害或实际移动。`NAUTILUS_STEP_EVADE` 表示闪身，翻滚仍使用 `NAUTILUS_DODGE_FORWARD`，两者共享单个高优先级缓冲槽，替换攻击缓冲；攻击进度达到 `attack_dodge_cancel_phase` 后等待自然结束。`NAUTILUS_INPUT_JUMP_HELD` 仅在地面累计蓄力时长，释放后提交 `NAUTILUS_JUMP`，按蓄力比例确定起跳初速度；地面起跳后允许一次空中再按（`NAUTILUS_JUMP_PRESS`），立即将径向速度设为 `jump_speed`。竖直积分仍走 Motion Provider。动作执行参数在 world.yaml，识别阈值在 Godot input_behavior.yaml。

## Action v0.1

新增 `modules/action` 无依赖 C++20 模块，包含 Policy/Tags、Timeline、CancelWindow、PriorityBuffer 和 Controller。Nautilus 全身攻击及闪避采用同一个 Timeline 和共享缓冲，消除原来独立的 swing/dodge 时钟及双缓存。跳跃使用同一标签准入，落地仍由 Motion Provider 决定；游戏拥有具体攻击链、伤害、位移与资源扣除。`templates/action/policies.yaml` 定义游戏标签与缓存优先级，`templates/combat/actions.yaml` 定义武器时序和取消条件。当前实际使用一个全身互斥组，其他组可以独立实例化，未新增动画混合树或网络能力。原生和 WASM 共用头文件，现有游戏 C ABI 不变。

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
- `InventorySystem` 独立维护玩家背包、商店库存、装备映射和物品事务；只开放业务操作、只读查询及存档快照。
- `EconomySystem` 独立维护货币、钱包、市场和流水，请求 InventorySystem 完成原有原子交易；距离和动作准入仍由 Game 判断。
- `CombatSystem` 独立拥有战斗规则、随机流和有界命中事件；`NpcSystem` 独立拥有 AI 感知规则、目标评分与兔子行为选择。
- `src/systems/` 将移动、战斗、NPC、玩家资产和快照按职责分离；角色位姿、动作时序和 NPC 执行状态仍由 Game 协调，P2 才迁移至共享 Actor Runtime。
- 不改变固定步顺序、C ABI、YAML 字段、资源或存档格式；原生与 WASM 编译同一批业务源文件。

系统测试：`ctest --preset dev -R nautilus.systems`，覆盖资产归属、重生回收、交易、命中事件队列与 AI 评分；全量 `ctest --preset dev` 验证原玩法。原生、Godot 与 WASM 统一引用 `games/nautilus/sources.cmake`。

## Nautilus P2 角色运行时

- `ActorRegistry` 以连续数组持有角色实例，用 ID 到索引的映射解析跨帧目标；重生更换 ID，旧目标和旧命令不再有效。
- `ActorRuntime` 独立拥有球面位姿、运动高度、受击状态和 Action Controller。CharacterManager 继续拥有属性及生命，InventorySystem 继续拥有装备。玩家专属输入、蓄力和武器上下文暂放可选 PlayerState，动物不分配这些容器。
- PlayerController 将 C ABI 输入翻译成 ActorCommand；AIController 生成同结构的攻击和移动意图。执行层使用实例 ID 验证命令，统一运动入口及现有命中结算；野兽前摇、冲撞、收招、眩晕和休眠使用每个角色的 Action Timeline，不再另存 timer。
- 原固定步顺序、公开 ABI、配置与存档格式不变。P2 不引入 ECS，不改变玩家武器动作定义；P3 才将玩家武器能力扩展为其他角色可选能力。角色控制器目前只负责命令转换，AI 目标策略仍由 Game 与 NpcSystem 组合。
- 新增 `nautilus.actor_runtime` 独立测试，覆盖实例隔离、命令身份、动作时钟及重生 ID 失效。

## Nautilus P3 武器能力系统（首版）

- `WeaponSystem` 只读武器能力配置，关联实际装备物品、动作集、射程和投射物参数；伤害属性继续归 Equipment/Character，避免重复数值权威。装备变更由原有原子事务完成，成功后从新穿戴解析能力，不额外保存易失步的注册表。
- `AbilitySystem` 加载动作集、逐招定义与角色自身攻击能力；在加载阶段将入口和连击引用编译为索引，拒绝跨动作集、缺失、重复和循环引用。F8 动作热调参验证成功且玩家动作结束后才整体替换定义；武器、动作集、内生能力在重启时加载。
- `CombatState` 从 PlayerState 分离为 ActorRuntime 可选组件；玩家拥有完整武器执行上下文，野兽使用同一能力解析器、Action Timeline 和命中结算入口，但保留现有冲撞执行策略。普通动物不分配武器上下文。投射物记录发射时装备编号与数值，换装不改变在途箭矢。
- 攻击准入、优先级、取消窗口仍由 Action Controller 和游戏规则协调；移动倍率由动作定义提供。现有轻重击、连击、采集、拉弓与换装默认参数保持不变。
- 公开 C ABI、装备实例和存档结构不变。动作配置升级 v2；不保留旧字段。现阶段装备目录仍为固定编号，Godot/Three.js 表现仍依赖既有映射；配置可重组已有装备能力、共享动作集，但任意新增装备及人形 NPC 全套武器执行未完成。P4 继续处理跨状态层仲裁，不在本阶段引入 GAS/ECS。
