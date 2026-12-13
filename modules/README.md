# 通用游戏模块

`modules/` 提供可跨游戏、跨引擎复用的 C++20 模块。**模块提供能力，游戏决定何时、如何使用。**

## 分类目录

源码按 `modules/<分类>/<模块名>/` 组织。模块名在整个仓库内唯一，分类只用于查找源码。例如 `motion/vehicle/` 仍通过 `#include <gamekit/vehicle/vehicle.hpp>` 和 `gamekit::vehicle` 接入。根工程的构建产物位于 `build/<构建目录>/modules/<模块名>/`。

| 目录 | 用途 | 模块 |
| --- | --- | --- |
| [`runtime/`](runtime/) | 实体与运行调度 | `actor`、`simulation`、`spawn`、`interest`、`significance`、`reservation` |
| [`motion/`](motion/) | 空间与运动 | `spatial`、`movement`、`navigation`、`physics`、`vehicle` |
| [`behavior/`](behavior/) | 感知与交互 | `ai`、`perception_memory`、`interaction`、`dialogue` |
| [`battle/`](battle/) | 动作与战斗 | `ability`、`action`、`status_effect`、`combat` |
| [`progression/`](progression/) | 角色与成长 | `character`、`needs`、`profession`、`research` |
| [`world/`](world/) | 世界与环境 | `terrain`、`weather`、`environment`、`growth`、`population` |
| [`industry/`](industry/) | 建设与生产 | `placement`、`construction`、`destruction`、`energy`、`production`、`logistics` |
| [`items/`](items/) | 物品与装备 | `inventory`、`equipment`、`loot` |
| [`trade/`](trade/) | 经济与交易 | `economy`、`market`、`contract` |
| [`activities/`](activities/) | 任务与活动 | `quest`、`objective`、`instance`、`world_event` |
| [`community/`](community/) | 组织与社交 | `organization`、`faction`、`reputation`、`territory`、`access_control`、`social`、`mail` |

## 跨模块事务

[Integration](integration/README.md) 包含 `loadouts` 与 `trade`。它们依赖多个基础模块，由[仓库级集成测试](../tests/README.md)验证。上表 51 个独立模块不依赖这一层。

## 设计原则

| 原则 | 约束 |
| --- | --- |
| 单一职责 | 每个模块只解决一类问题。具体玩法留在游戏层，引擎相关代码留在适配层。 |
| 最小依赖 | 只引入必要依赖并显式声明。基础模块之间互不依赖，由宿主按需组合。 |
| 宿主驱动 | 宿主决定调用顺序，按需提供时间、随机数和世界查询，协调跨模块操作。 |
| 状态自治 | 每份权威状态只有一个写入方。计算型模块不保留业务状态，管理型模块的实例彼此隔离。 |
| 接口一致 | 只通过公开接口交互。同类操作的命名、语义和错误处理保持一致。 |
| 按需抽象 | 只为实际出现的玩法差异引入参数、配置或策略。 |

## 迁移验收

单元测试和性能基准源码统一放在模块的 `tests/` 目录。基准使用独立的 `<模块名>_benchmark` 目标，单独运行。

将单个模块及其声明的依赖放入空白工程，无需修改模块源码，即可独立编译、通过测试、运行示例和性能基准。

在仓库根目录执行 `python3 tests/standalone/verify.py`，可逐个验证全部独立模块。见[独立接入与依赖说明](../tests/standalone/README.md)。

[实现与验收细则、历史审查记录](../docs/module-verification.md)

## 模块介绍

点击模块名可查看接口、示例和构建方法。[采样任务示例](../tests/integration/quest_rewards/README.md)演示宿主如何组合任务、目标、预约和掉落，并处理过期凭证与重复提交。

### 实体与运行调度 · `runtime`

| 模块 | 主要职责 | 使用示例 |
| --- | --- | --- |
| [Actor 实体管理](runtime/actor/README.md) | 按编号注册、查找和移除运行中的实体，管理无人、AI 和玩家三种控制状态，保证表内玩家和会话绑定唯一。 | 玩家接管一名队友时切换控制权，保留队友的实体编号和角色数值。 |
| [Simulation 模拟调度](runtime/simulation/README.md) | 将经过的时间换算成固定步数，限制补帧次数，按实体编号错峰更新。可为每轮任务设置数量和时间预算，也可用执行器并行处理独立任务。 | 世界每秒推进 50 步，NPC 每秒决策 5 次，分散到不同步执行。 |
| [Spawn 生成与刷新](runtime/spawn/README.md) | 候选点筛选、加权选择、容量和刷新冷却。 | 据点有空位时，按宿主提供的随机样本选择生成条目。 |
| [Interest 兴趣管理](runtime/interest/README.md) | 按观察者维护订阅，计算进入、离开与预算内的更新列表。 | 远离后移出订阅，再次靠近时补发完整状态。 |
| [Significance 重要性分级](runtime/significance/README.md) | 多观察者距离、分级滞回和更新频率建议。 | 任一玩家靠近时恢复完整更新，离开缓冲区后再降频。 |
| [Reservation 资源预约](runtime/reservation/README.md) | 管理限量资源的预约、到期和释放。 | 两名角色申请同一工位，只有获得有效预约的一方可以使用。 |

### 空间与运动 · `motion`

| 模块 | 主要职责 | 使用示例 |
| --- | --- | --- |
| [Spatial 空间查询](motion/spatial/README.md) | 用稀疏三维网格索引实体位置，支持直角坐标和球面上的范围查询、最近邻查询，以及 XZ 平面的圆形和扇形筛选。 | 在星球表面按弧长查找角色周围 10 米内的资源点。 |
| [Movement 运动计算](motion/movement/README.md) | 根据速度、加速度和时间步长计算位移与末速度，支持曲线采样、冲量分步和距离限幅。宿主持有位姿并合成多种位移。 | 角色跳跃时，逐步计算重力作用下的上升高度和下落速度。 |
| [Navigation 地面寻路](motion/navigation/README.md) | 从三角形地表构建导航网格，查找最近可行走点、判断两点是否可达并返回路径拐点。当前 Recast 后端不支持球面全局寻路。 | 为 NPC 规划穿过 L 形走廊的路线，游戏根据拐点引导 NPC 前进。 |
| [Physics 物理世界](motion/physics/README.md) | 管理碰撞体、刚体模拟和角色移动，处理碰撞与地面支撑。默认使用 Jolt，碰撞体结构不变时可在同一世界内回滚。 | 角色向墙面移动时，根据碰撞约束确定实际能到达的位置。 |
| [Vehicle 载具](motion/vehicle/README.md) | 座位占用、换座、驾驶资格交接 | 两名角色争同一座位只有一人成功，交接失败保留原驾驶员。 |

### 感知与交互 · `behavior`

| 模块 | 主要职责 | 使用示例 |
| --- | --- | --- |
| [AI 感知与决策](behavior/ai/README.md) | 根据宿主提供的观测和规则筛选目标、评价候选行为，返回行为编号、期望速度或阵型偏移。支持批量决策，记忆和指令执行由宿主管理。 | 动物根据附近的果丛和玩家选择觅食或跟随，游戏再安排移动。 |
| [PerceptionMemory 感知记忆](behavior/perception_memory/README.md) | 记录最后观测、丢失时刻、共享线索和超时遗忘。 | 目标离开视野后，追踪者依据同伴的新目击更新位置，搜索期限保持不变。 |
| [Interaction 交互选择](behavior/interaction/README.md) | 指定或自动选择目标，检查触及距离、朝向、可用性和优先级。 | 先尝试喂食，再按游戏指定的顺序检查可采摘的果丛。 |
| [Dialogue 对话](behavior/dialogue/README.md) | 对话分支、可选项与结束判定 | 区分没有满足条件的选项与对话正常结束。 |

### 动作与战斗 · `battle`

| 模块 | 主要职责 | 使用示例 |
| --- | --- | --- |
| [Ability 能力管理](battle/ability/README.md) | 记录能力的授予来源，检查激活条件，生成资源消耗计划，管理独立冷却、共享冷却和充能次数。宿主负责扣除资源和执行效果。 | 两件装备都授予冲刺能力，卸下其中一件后，角色仍可通过另一件使用冲刺。 |
| [Action 动作控制](battle/action/README.md) | 管理动作时间线、动作组互斥、标签和取消窗口。根据当前状态判断新输入能否开始、打断或按优先级缓存。 | 翻滚尚未结束时先缓存下一次输入，游戏在允许衔接时重新检查并执行。 |
| [StatusEffect 状态效果](battle/status_effect/README.md) | 按目标和来源跟踪效果的持续时间、叠加层数和标签，发出周期、到期和移除事件。宿主根据事件和标签应用具体效果。 | 持续恢复效果每隔一秒触发一次，游戏根据当前层数恢复生命值。 |
| [Combat 战斗计算](battle/combat/README.md) | 根据接触数据、攻防数值和随机采样判断命中与暴击，按配置顺序计算护甲、抗性和格挡造成的减伤。 | 算出一次命中的最终伤害后，游戏将生命值变化提交给 Character。 |

### 角色与成长 · `progression`

| 模块 | 主要职责 | 使用示例 |
| --- | --- | --- |
| [Character 角色数值](progression/character/README.md) | 管理角色的基础属性、等级成长、阵营标识和生命值、体力等资源，按来源计算属性加成。 | 角色升级后重算体力上限，卸下装备时撤销该装备提供的加成。 |
| [Needs 需求](progression/needs/README.md) | 按速率和时间推进有界需求值 | 在相同速率下，分步和一次推进得到相同的饱和结果。 |
| [Profession 职业](progression/profession/README.md) | 多职业学习、熟练度和等级 | 职业分别学习和练习，达到该职业末级阈值后封顶。 |
| [Research 科技研究](progression/research/README.md) | 前置依赖、研究进度与解锁 | 发现依赖环时拒绝建树，已解锁节点不重复通知。 |

### 世界与环境 · `world`

| 模块 | 主要职责 | 使用示例 |
| --- | --- | --- |
| [Terrain 局部地形](world/terrain/README.md) | 高度网格、双线性采样、矩形挖填 | 整块检查高程范围，任一点越界或溢出时地形不变。 |
| [Weather 天气](world/weather/README.md) | 按气候、种子和绝对模拟步查询天气与昼夜变化。 | 读档时用相同种子和时刻直接恢复当天的天气。 |
| [Environment 环境暴露](world/environment/README.md) | 按时段累计低于和高于安全区间的暴露量 | 分别统计两侧读数与阈值的差值乘以时长，避免冷热相互抵消。 |
| [Growth 生长与再生](world/growth/README.md) | 分阶段生长、分段倍率、成熟判定和采后再生。 | 果树在干旱时暂停生长，采摘成功后重新计时。 |
| [Population 人口](world/population/README.md) | 迁入迁出、岗位容量和就业 | 分配人数同时受剩余岗位和未就业人口限制。 |

### 建设与生产 · `industry`

| 模块 | 主要职责 | 使用示例 |
| --- | --- | --- |
| [Placement 放置校验](industry/placement/README.md) | 地形许可、圆形与旋转矩形占地和最小净距。 | 宿主提交周边障碍，预览返回首个冲突及原因。 |
| [Construction 构件连接](industry/construction/README.md) | 指定插槽吸附、单父支撑与拆卸 | 占用插槽不能再次连接，有子构件时拒绝拆除支撑。 |
| [Destruction 结构损坏](industry/destruction/README.md) | 局部构件耐久、批量损坏与失效清单 | 一批内相同构件只扣一次耐久，已失效构件不会再次报告。 |
| [Energy 能源分配](industry/energy/README.md) | 单步发电、供电、充放电和弃电 | 按需求顺序分配，供电与剩余能量守恒。 |
| [Production 生产制作](industry/production/README.md) | 按配方、批量和速度倍率计算投入、产出与耗时，管理每个生产单元的串行队列、取消退料和成品领取。 | 工作台连续制作三批木板，游戏在任务入队时扣除木材，领取时将成品放入背包。 |
| [Logistics 物流](industry/logistics/README.md) | 运力占用、在途配送、到达与取消 | 取消或确认到达后只释放一次运力，货物交付由宿主提交。 |

### 物品与装备 · `items`

| 模块 | 主要职责 | 使用示例 |
| --- | --- | --- |
| [Inventory 背包与库存](items/inventory/README.md) | 管理物品定义、实例、容器和归属，检查格位、容量和重量，支持堆叠、拆分、合并、跨容器转移和批量增减。 | 从仓库的一堆木材中取出 5 个放入背包，其余木材留在原处。 |
| [Equipment 装备管理](items/equipment/README.md) | 按槽位布局和物品类别校验装配条件，记录各槽位占用的物品实例，提供属性修正说明。 | 换上新靴子时检查脚部槽位，组合层协调物品转移并更新角色的速度加成。 |
| [Loot 掉落计算](items/loot/README.md) | 根据宿主提供的随机样本、概率和权重计算产出清单。 | 打开宝箱时计算固定奖励和一组互斥的额外奖励。 |

### 经济与交易 · `trade`

| 模块 | 主要职责 | 使用示例 |
| --- | --- | --- |
| [Economy 经济与交易](trade/economy/README.md) | 管理货币、钱包、市场报价和交易流水，以整数最小货币单位结算。宿主负责实物交付，已成功的相同请求可安全重试。 | 玩家购买材料后因网络超时重发同一请求，不会再次扣款或发货。 |
| [Market 市场](trade/market/README.md) | 买卖挂单、价格与时间优先撮合、撤单 | 结算回调失败保留订单，部分成交后只能撤回余量。 |
| [Contract 委托](trade/contract/README.md) | 交付回执、履约与到期违约 | 同号交付不重复累计，截止刻度起拒绝新交付。 |

### 任务与活动 · `activities`

| 模块 | 主要职责 | 使用示例 |
| --- | --- | --- |
| [Quest 任务管理](activities/quest/README.md) | 管理任务接取、放弃、完成与重复限制。 | 游戏确认收集目标已达成，再提交任务完成。 |
| [Objective 目标进度](activities/objective/README.md) | 管理累计数量和去重发现，判断是否首次完成。 | 采集三件材料达成数量目标，反复发现同一地貌只登记一次。 |
| [Instance 副本挑战](activities/instance/README.md) | 队伍准入、关卡进度与代次重置 | 副本重置后，旧代次请求不能改变新挑战。 |
| [WorldEvent 世界事件](activities/world_event/README.md) | 按绝对刻度触发、切换阶段和结束 | 跨步补齐所有阶段，重复推进不再发出结束通知。 |

### 组织与社交 · `community`

| 模块 | 主要职责 | 使用示例 |
| --- | --- | --- |
| [Organization 组织管理](community/organization/README.md) | 组织创建、成员邀请、角色变更和领导权转移。 | 队长移交领导权后保留普通成员身份。 |
| [Faction 阵营关系](community/faction/README.md) | 有向关系、双向规则和默认态度查询。 | 城卫对盗贼持敌对态度，商人保持中立。 |
| [Reputation 声望与好感度](community/reputation/README.md) | 按上下限调整数值并根据阈值计算等级。 | 喂养后增加好感度，由游戏决定何时改变跟随行为。 |
| [Territory 领地控制](community/territory/README.md) | 管理归属、认领、转让、释放和争夺进度。 | 转让星球后，游戏按原有家园规则更新玩家的居住关系。 |
| [AccessControl 资源访问控制](community/access_control/README.md) | 按资源管理归属、访问范围和个人授权，根据宿主提供的组织身份计算有效权限。 | 仓库所有者授权访客查看和存入物品，访客仍无权取出。 |
| [Social 社交](community/social/README.md) | 好友申请、解除关系与屏蔽 | 双向好友关系和单向屏蔽分别校验。 |
| [Mail 邮件](community/mail/README.md) | 投递、附件领取与重试 | 交付失败可以重试，成功后不再发放。 |

临时队伍复用独立的 [Organization](community/organization/README.md) 实例。成就复用 [Objective](activities/objective/README.md) 的首次完成结果。两项均有独立用例，避免重复维护成员关系和目标进度。
