# Nautilus · 螺屿 v0.4

追击时视线被遮挡，敌人先调查最后目击点，再按移动方向和两侧挑选最多三个局部落点。附近同阵营追击者可以共享更新的目击点，按实例错开搜索顺序。隐蔽射手的初始线索和反击起点沿来箭方向估计。重新目击恢复追击，超时后野兽归巢、人形重新选敌或巡逻。F8 的 `world.yaml` 中 `enemy_search_duration_s` 默认 5 秒，设为 0 关闭搜索。`enemy_search_radius_m` 默认 3 米，设为 0 仅调查线索点。搜索沿用局部避障，无法保证绕过复杂障碍。

玩家命中敌人时，受击者及其周围的同阵营敌人优先追击该玩家。F8 的 `world.yaml` 中 `enemy_assist_range_m` 默认 5 米，设为 0 只保留自身反击。致命命中也召集同伴，支援不连锁，兔子仍逃跑。反击期间以玩家最近一次触发追击的位置为中心，野兽按 `beast_leash_m`、人形敌人按自身警戒距离解除追击优先级。

存活角色在高度重叠时互相阻挡，包括人形之间和动物之间。水平间距取双方移动半径之和。人形使用 `world.yaml` 的 `player_radius_m`，动物使用 `templates/combat/geometry.yaml` 中对应的身体半径。场景障碍同样使用移动方自身的半径。步行可以贴边侧滑，闪避、击退和冲撞也检查身体碰撞。

Godot 桌面端与 Three.js 网页端共用同一权威服务端。启动、操作和跨端验收见 [局域网合作](docs/lan.md)。

引擎无关的星球家园游戏业务。最终 Three.js 产品位于 [adapters/threejs/nautilus](../../adapters/threejs/nautilus/)，美术统一位于根 [assets](../../assets/)。

## 星球家园

在自己的星球按 H 打开家园，也可以装备建造锤后按主手键。靠近营地制作设施套件，选择空地、旋转预览并确认放置。靠近设施就能使用它。

| 设施 | 初始目录中的玩法 |
| --- | --- |
| 仓库 | 每座仓库有 24 个格子、100 千克容量。按物品和数量存取。 |
| 灵田 | 每次消耗一颗种子，30 秒后收获两株灵草。 |
| 丹炉 | 两株灵草炼制 20 秒得到一颗回血丹。受伤后服用，最多恢复 20 点生命。 |

每颗星球独立使用 [AccessControl](../../modules/access_control/README.md) 管理建筑访问权限。私人建筑按玩家授权，组织建筑按当前成员权限判定。仓库和生产设施共用同一份策略，升级、授权和访问范围变更共用建筑修订号。游戏层检查交互距离、设施占用和任务归属，有未结算私人任务时保留发起人的查看与领取权限。

[家园目录](templates/home/catalog.yaml)使用第 4 版格式。套件的 `kit_recipe` 与设施的 `production.recipe` 共用 [Production](../../modules/production/README.md) 配方格式，按 `inputs`、`outputs` 和 `duration_ms` 声明。套件耗时为 0，使用库存批量事务即时制作。灵田与丹炉各自使用一条生产队列。每个设施实例具有公共、个人或组织归属及权限；生产队列、设施等级、仓库格位和任务的现实时间截止点持久保存，离开星球或关闭游戏后仍可在返回时结算。背包满时成品留在设施内，有存货、作物或未领丹药的设施须先取空才能拆除。旧版开发存档需要重新开局。


## 运行

仓库根目录执行：

```bash
./scripts/build.sh all
./scripts/run_web.sh
```

访问 http://localhost:8080/nautilus/ 。输入服务器地址和房主提供的网页加入码。点击远处的星球，或在目录中选择目的地并点击“前往”。选择公共星球会自动分线，选择分线编号可与队友会合。太空、室内和副本也可从目录直接进入。各星球具有固定坐标、独立天气、昼夜和生态。玩家资产随玩家迁移，建筑、植物和当地商店留在原地表实例。

## 代码结构与配置

- include/nautilus/、src/：Universe、Game、天气、地形、生态、家园、玩家与星球数据持久化；游戏层组合[通用模块](../../modules/README.md)。
- templates/universe.yaml：区块、Seed、坐标最小间距、星球权重、分线与空间实例数量、所有权策略。
- templates/planet/、templates/climate/：四种星球地形与气候；每颗星球全部使用统一程序化生成及天气系统。
- templates/presentation.yaml：全局美术资源 ID 引用。
- tests/：原生业务、星球生成、Universe 和当前 C ABI 测试。

## 存档与开发规则

联机存档由服务端持有。SQLite WAL（世界数据 schema 19）分记录保存宇宙目录、玩家资产与场景位置、星球进度及完整资产回执；客户端保存随机身份凭证及待确认请求。开发阶段不进行历史版本迁移；不匹配时重新开始。旧存档不自动导入或删除。

C++ 核心通过 [nautilus_api.h](include/nautilus/nautilus_api.h) 暴露游戏级接口；游戏适配不直接修改业务状态。原生数据位于 build/dev/games/nautilus/data。联机宿主可同时运行多颗星球，桌面和网页玩家通过星图独立旅行。

详细说明见 [宇宙设计](docs/universe-design.md)、[接口设计](docs/design.md)、[后续路线](docs/product-roadmap.md)。

## 测试

```bash
ctest --preset dev -R nautilus
node adapters/threejs/nautilus/wasm-smoke.cjs build/web/site
node adapters/threejs/nautilus/browser-smoke.cjs build/web/deps
```

浏览器回归需要本地站点及 Playwright、Chromium。所有本地脚本只检查和复用已准备依赖，不下载。

## P1 业务拆分

`include/nautilus/systems/` 是业务子系统接口；`src/systems/` 存放库存、经济、玩家资产协调、移动、战斗、NPC 与快照的实现。库存、经济、战斗规则/事件、AI 规则分别由独立对象所有；角色运行时仍由 Game 协调，后续 P2 单独迁移。固定步顺序和现有存档/C API 不变。
新增独立业务系统回归测试 `nautilus.systems`；原生与 WASM 共用 `sources.cmake`。

P2：角色运行时见 `include/nautilus/actor/` 与 `src/actor/`；输入控制器位于 `controllers/`，通过 ActorCommand 共享动作、移动执行。新增 `nautilus.actor_runtime` 回归测试。

## P3 武器与能力配置（首版）

`templates/combat/weapons.yaml` 将装备物品定义映射至动作集，可分别配置攻击距离、投射物蓄力/速度和格挡能力；`movesets.yaml` 声明轻重击入口、命中类型及采集能力；`actions.yaml` v2 使用 moveset 而非 gear 编号，定义逐招时序、体力、连击、取消窗口和主动移动倍率；`innate.yaml` 声明野兽自身冲撞能力。旧动作 YAML 不兼容，使用仓库新文件。启动时校验所有引用，F8 应用动作配置前先完整校验，动作集、自身能力、武器数值和动画可在 F8 应用，涉及装备结构的调整在新家园使用。

武器属性仍由 Equipment 模块提供。动作集共享只读定义，固定步按索引读取；换装成功后下一次动作从实际穿戴解析能力。新增 `nautilus.abilities` 测试覆盖动作集共享、独立射程、非法引用、连击、装备切换和自身能力。当前装备目录与客户端表现仍使用固定装备编号，新增任意装备物品的全链路配置化、人形 NPC 完整武器执行留待后续迁移，不宣称已经支持。

## P4 状态域与动作仲裁

`actor/state_controller.hpp` 聚合生命周期、移动、动作、装备、效果和输入标签；`actor/status_effect.hpp` 定义游戏效果和叠加策略。[StatusEffect](../../modules/status_effect/README.md) 管理硬直、硬直冷却、定时无敌和霸体，击退与韧性由角色运行时持有。全身动作与装备切换使用独立时间线，默认互斥；移动保持独立，不需要复制角色状态。逐招取消窗口优先于动作优先级，标签授予与动作实例绑定，结束、取消及死亡时撤销。普通格挡硬直默认中断当前动作及待换装；动物受击硬直默认暂停原动作。

配置：`templates/action/policies.yaml` v2 增加各动作族组别和标签，`groups.yaml` 声明当前互斥拓扑，`templates/status/effects.yaml` 定义硬直反应；`templates/combat/actions.yaml` v3 增加逐招 required_tags、blocked_tags、granted_tags。旧配置不兼容；F8 可应用逐招动作、准入策略和状态规则。新增 `nautilus.state_controller` 测试。当前仅实现必要的两组时间线，不引入上半身独立动画执行或完整 GAS。

## P5 性能配置与基准

`templates/performance.yaml` 管理空间哈希、感知/决策分频、障碍物脏更新、天气缓存及活跃资源队列。原生 50Hz 模拟精度保持不变。Godot F7 查看性能诊断。

```bash
cmake --preset release
cmake --build --preset release --target nautilus_performance_benchmark -j2
./build/release/games/nautilus/nautilus_performance_benchmark ./build/release/games/nautilus/data
```

同一 Seed 下输出 10/50/100/500 NPC 的参考/优化对比 CSV，报告 CPU 固定步 mean/P95/P99、阶段耗时及候选计数。真实渲染帧率需在 Godot 端另测。新增 `nautilus.scheduler` 和 `nautilus.spatial_index` 测试。

## P6 LOD 与预算
`templates/lod.yaml` 定义模拟和表现 LOD；可关闭 simulation.enabled 进行 P5 对照，关闭 animation.enabled 恢复 NPC 原动画更新。F7 显示分级及预算计数。原生基准现在输出 reference/p5/p6 三档；新增 `nautilus.lod` 测试。非活跃星球维持已有 Universe 抽象推进，未做网格 LOD 或多线程。

## P7 数据交互与表现优化

新增库存版本号接口及缓存，Godot 普通刷新使用紧凑按列快照、静态景物 MultiMesh、对象池和增量节点更新；原有 C ABI 与存档保持兼容。权威 ActorRuntime 不迁移为全量 SoA，多线程待实测收益明确后再做。

```bash
cmake --preset release
cmake --build --preset release --target nautilus_performance_benchmark -j2
./build/release/games/nautilus/nautilus_performance_benchmark ./build/release/games/nautilus/data --stress
```

输出 100/500/1000/2000 NPC 原生固定步对照 CSV；不能代表真实密集战斗或 Godot GPU 帧率。

## R1 业务系统职责收敛

SpatialSystem 独立拥有索引、几何提供者和障碍缓存；MovementSystem 执行水平/垂直运动；ActionSystem 负责输入动作、准入、蓄力、连击、闪避、体力及取消；CombatExecutor 负责接敌、命中、箭矢、扫掠和攻击收尾（CombatSystem 仍拥有规则、随机流与命中事件）；NpcSystem 负责 NPC 执行与 LOD 预算。Game 保留实例生命周期、世界容器、存档和跨系统命令接线，固定步顺序不变。系统实现不依赖 Game 头，也不使用 friend 或全局服务定位器。R2 的玩家/NPC 武器能力统一、R3 的物品实例化不属于本次。

## R2 角色级战斗

玩家和武装 NPC 共用武器定义、动作启动、体力/连击及 CombatExecutor。野兽通过相同命令入口解析自身能力。阵营依据角色模板的 faction，投射物记录发射者实例。新增 `nautilus.shared_combat` 验证 NPC 对 NPC 战斗；默认星球随机生成 30 名掠夺者，野生动物中立。新角色在院门口空装出生，初始装备从背包自行穿戴。

## R3 数据驱动装备

新增装备时在 `templates/equipment/catalog.yaml` 登记定义、物品与装备模板、visual/icon/blade；创建对应 inventory/equipment YAML，并在 `templates/combat/weapons.yaml` 为手持装备绑定现有 moveset（可独立配置射程、拉弓与箭速）。复用美术表现即可，无须 C++ 枚举或客户端逐件判断。新外观在 `config/gear_visual.yaml` 增加 visual 条目。存档升级至 v4，旧版开发存档不兼容；快捷栏按实例而非定义绑定。新增 `nautilus.dynamic_gear`。

## R2.1 完整角色级战斗

`ActorInputState` 和 `AbilityRuntime` 属于所有武器角色；玩家/AI 只生成统一命令。固定步对全部角色按同样的状态、动作、换装、运动、命中、收尾阶段执行。角色级几何请求带 actor ID、身体种类、候选高度及实际防御者装备；两端使用角色战斗帧驱动表现，Godot 同型人形共用同步隐藏采样骨架。普通人形韧性由 `human_poise` 配置。

`templates/combat/actors.yaml` 默认生成剑士、斧手和弓手，可调整出生点、阵营、穿戴和备用武器。NPC 独立库存、同实例换装，重生保留实例；自动追击、蓄力、格挡、闪避及择械仍是 AI 策略。玩家有本地 UI 与即时重生规则，不影响伤害和动作执行。Three.js 共用原生数值几何路径，Godot 使用真实采样；不保证两引擎几何完全相同。

新增 `nautilus.combatants` 与扩展 `nautilus.shared_combat` 验证角色身份无关的蓄力、体力、闪避、跳跃、换装和扫掠提供者。几何回调 ABI 改动需重编客户端；未改变存档 v4 结构，配置出生 NPC 不持久化战斗进度。

## R2.2 公共战斗几何与角色表现

`templates/combat/geometry.yaml` 是米制受击体、刀刃、盾牌、投射物发射挂点及攻击接触相位的唯一配置。Godot 和 Three.js 正常游戏均通过 `nautilus_set_pose_sampler` 注册独立隐藏骨骼采样器：输入为 ActorId、身体类型、实际装备、世界根位置、动作名及权威归一化相位，输出仅为挂点仿射变换。C++ 使用同一胶囊、扫掠、盾牌盒和射线算法结算；采样失败报告错误，绝不静默退回数值攻击。

- 所有武器角色共享相位、根位置、实际装备与动画帧。普通模型复用相同身体类型采样器；采样与动画 LOD、可见骨架、镜头、渲染帧率解耦。
- 刀刃连续固定步端点与子步轨迹、盾面优先接触、箭矢胶囊/盾面首次接触、持弓实际挂点发射均使用公共算法。闪避、阵营、距离、障碍及伤害仍由现有规则校验。动物冲撞仍是显式身体路径代理，不假设有武器骨骼。
- 盾牌独立 visual 绑定盒尺寸/偏移/格挡相位，弓箭独立 visual 绑定发射偏移；持弓时不允许使用隐藏副手盾牌格挡。
- 初始化及动作热更新检查现有动作/装备的真实挂点采样是否可用；F9 受击体读取 C++ 胶囊、轨迹读取实际采样，玩家/NPC 独立拖尾。原生无骨架环境保留参考数值近战和测试探针，不作为已注册提供者的失败回退。运行时 ABI 已更新，重新构建两客户端；存档 v4 不变。
- `nautilus.combat_geometry` 验证胶囊/线段/射线/盾盒及相位；`nautilus.shared_combat` 扩展验证同模型两个控制者通过采样接口的空挥和盾面防御一致性。子步扫掠为有限采样，不是任意变形网格的精确连续碰撞；不同引擎的 glTF 导入及骨骼浮点结果还需真实运行对照。


## R1.1 会话组合根收敛

- `WorldSystem` 持有资源、植物、建筑、场景、探索标记和冷却队列，负责索引重建、采集、制造、建造与星球进度恢复。战斗只读取资源，以索引命令请求采集。
- `PlayerAssetsSystem` 持有实例快捷栏与玩家库存投影缓存，负责初始发放、装备门禁、库存操作与交易接线；物品、装备及钱包的权威仍属于库存与经济系统。
- `ActorLifecycleSystem` 负责角色模板、初始角色、野生动物和武装 NPC 的生成及重生恢复；角色实例仍属于 ActorRegistry。
- `GameHost` 持有 Organization 的权威状态，场景共享只读视图。游戏沿用创建者编号作为组织编号，未开放解散与移交命令。领导者身份和普通成员的资产权限分开判断，AccessControl 只接收映射后的权限。
- Faction 提供阵营关系。Spawn 筛选出生点并检查数量上限，游戏负责随机采样、地表查询和实体生命周期。Significance 按观察距离分级，Simulation 执行调度。
- Weather 按星球时间采样。游戏将天气换算为果丛生长倍率，再调用 Growth 推进剩余时间。矿木资源和离线再生按原速推进。Placement 使用游戏提供的球面距离检查净距，建造系统负责提交。
- Interaction 根据游戏提供的候选选择交互目标。空手可以采果，持有果实时优先喂食附近可喂养的家兔。Reputation 记录星球好感度，Objective 记录角色的七种图鉴发现。两者沿用现有存档字段。
- Territory 记录星球归属。游戏继续判定公共星球、玩家资格、持有上限、搬家和家园关系，不开启争夺玩法。
- PerceptionMemory 保存 NPC 最后看到的目标线索。同伴的新目击可以更新线索，搜索超时仍从自身丢失目标时开始计算。
- Interest 按观察者维护地表订阅和更新预算，位置通道复用排序规则。宿主负责查询空间候选、筛选交战关系和发送数据。直角坐标场景继续按原有规则发送全量可见列表。
- `SessionPersistence` 负责捕获/恢复时的跨领域协调，失败由 Universe 丢弃候选；`EnvironmentSystem` 负责天气及星球时钟；`SessionEvents` 持有有界消息队列。
- Game 保留系统装配、输入路由、固定步调度、公开 C ABI 投影与配置协调；各领域不反向依赖 Game。固定步顺序、存档结构、客户端 ABI 与随机流保持不变。
- `nautilus.system_boundaries` 增加独立领域系统的快捷栏、资源恢复、冷却、重生、环境和消息队列回归。


## 武器能力组合 P1

`templates/combat/weapons.yaml` 升级至 v2，仅接受 `capabilities` 映射。attack 与 guard 独立声明，可同时存在，攻击动作集、射程、蓄力及投射参数只属于 attack，格挡盒与实际挂点只属于 guard。默认铁剑同时支持攻击与格挡，盾牌只支持格挡；默认弓保持瞄准行为。副手有效格挡优先，持弓占用副手时只允许主手自身的格挡。没有有效防御能力时右键不进入格挡、不阻断其他动作。主手提供攻击的现有输入绑定在 P1 保留，任意手/多输入能力路由属于 P2；动画与射程默认值配置化属于 P3。客户端读取 C++ 解析出的 guard_gear 与攻击能力字段，ABI 同步更新，存档格式不变。配置与核心回归覆盖动态武器、主手防御、副手优先、玩家/NPC 一致性及非法配置拒绝。


## 武器能力组合 P2：输入通道与装备解耦

`weapons.yaml` v3 为每个装备声明 primary / secondary 绑定（attack、guard、aim 或 none），以及竞争优先级；高优先级获胜，同优先级主手先于副手。武器占用副手时由 occupies_off_hand 声明，保留装备与存档，仅暂时禁用副手能力和表现。攻击和防御均可来自任一手，采样使用各自声明的真实挂点。攻击按下、释放、重击、连段及缓存记录通道和装备实例，不允许错误通道释放或换装后执行旧意图。AI 查询同一绑定，当前优先选择主通道攻击、否则次通道；更复杂的技能选择留给 P5。Godot 与 Three.js 读取权威绑定，不自行判断剑盾类别。快捷栏可切换两手装备，存档 v4 不变；C ABI 与客户端同步重编。后续 P3 已移除类别默认值并将动画参数配置化。


## 武器能力组合 P3：数值与动画配置

`weapons.yaml` v4 是武器射程、投射参数、格挡角度/减伤/体力、准备/瞄准/格挡/换装动画的唯一配置来源。移除 `world.yaml` 中旧的剑斧弓及格挡专属参数；没有类别回退或旧版解析。普通近战的非投射能力使用 `projectile: null`；投射能力显式声明飞行速度、充能时长、伤害/速度倍率、发射点几何和动画。碰撞与可见姿态读取同一配置。F8 可在攻击、格挡、换装和在途投射物结束后热更新武器数值及动画，结构、输入绑定或几何挂点变动需重建会话。世界通用动作策略、完美格挡时机、反击窗口、硬直和移动规则仍为通用配置，不复制至每件武器。C ABI 角色快照新增动画字符串，两端须重新构建；存档 v4 不变。


## 武器能力组合 P4：能力执行统一

角色固有能力、空手和装备招式使用 [Ability](../../modules/ability/README.md) 管理授予与激活。装备按实际物品实例区分来源，AI 换装预览不会修改真实授予。蓄力只检查条件，正式释放时先准备动作，再按消耗计划扣除体力并提交。现有招式不启用额外冷却或充能，预测与读档从角色和装备重建能力集合。

`AbilityRequest` 统一激活、按下、松开及直接采集意图；玩家与 NPC 使用同一请求入口。 `AbilityRuntime` 保存角色自身的能力执行上下文，有限动作沿用 Action Timeline，`AbilityExecution` 是按需派生的机制和阶段视图，不复制时钟。格挡与瞄准共用 `SustainedAbility`，来源变化或结束时清理，完美格挡窗口每次持续防御只消费一次。ActionSystem 负责准入、时序、结束、缓冲、取消及防御体力；CombatExecutor 只接收类型化效果与执行时间区间，负责选目标、扫掠、发射、采集与接触碰撞。野兽自身能力保留轻量角色时间线，不额外分配人形装备状态；NPC 不再推进其战斗时钟。直接采集作为无需武器的即时世界交互保留，经过相同动作门禁与采集提交接口。移除玩家/NPC 专用战斗推进和旧防御计时字段。公开 C ABI、武器配置 v4、存档不变。


## 武器能力组合 P5：NPC 能力决策

NPC 通过 ActionSystem 的只读 AbilityOptions 获取实际输入通道的轻重击、射程、时序、体力、格挡及闪避准入；备用实例按目标槽预览替换后的完整绑定。NpcSystem 依据 `templates/ai/combat.yaml` 评估伤害效率、接敌代价、体力、远近与敌方恢复/防御机会，优先选择有收益且可负担的能力，而非固定主手/角色 ID。威胁由敌人的 AbilityExecution 与真实射程确定；仅在允许取消且体力足够时格挡或闪避。换装收益阈值与冷却减少来回切换，蓄力绑定原通道/目标，目标失效或被遮挡时取消准备。低体力等待恢复。NPC 仍只提交命令，实际准入、扣体力、装备事务、碰撞与动画继续共用 P4；无需改通用模块、C ABI、存档或武器 v4 配置。暂不包含团队战术、全局寻路或多层行为树。


## 武器能力组合 P6：综合回归验收

- 基线 `cc0b64d`：原生 44/44、WASM 冒烟、已有性能基准与 Godot 桥接编译通过；浏览器镜头断言失败、Godot 场景资源 HTTP 403。该基线不是完整双端验收。
- 镜头预览回归隔离业务推进但保留真实渲染和输入；指定世界相机，保留位置与头像不变断言。换装统一读取配置动画，默认采用现有持剑待机动作的过渡（`sword_idle`），Godot 叠加真实上肢轨道，不重写根/腿动作。隐藏骨架启动和调参验证必须包含换装动画。
- 新增双手能力占用、WASM 装备与存档回归、次通道释放校验；修正可用投射能力标签、候选换装评分比较。双手占用只屏蔽副手能力与可见表现，装备及被动属性仍保留，未改变通用装备规则。
- 武装 NPC 性能单独运行：`cmake --build --preset release --target nautilus_performance_benchmark` 后执行 `./build/release/games/nautilus/nautilus_performance_benchmark ./build/release/games/nautilus/data --combatants`。10/50/100 人、两阵营混合装备、固定 Seed，50 步预热和 200 步测量，输出真实固定步平均值、P95/P99、活跃峰值和人形之间命中事件。为隔离场景遮挡，使用可见性测试提供者；不代表真实引擎骨骼、GPU 帧率或全局寻路。
- 双端完整通过、实际骨骼碰撞及可见动画人工验收前，P6 不标记完成；外部资源失败须保留失败状态与具体资源日志，不用占位资源绕过。


## 动作域职责收敛（架构 P1）

ActionSystem 仅负责统一动作请求、固定步协调、跨域状态取消；内部组合 ActionQueries（只读标签/准入/能力快照）、AbilityActions（攻击、持续能力及自身能力）、LocomotionActions（跳跃/闪避）、EquipmentActions（换装）。ActionContext 仅集中既有依赖与体力操作，组件不复制角色状态或时间线，不反向访问 Game 或 ActionSystem。所有动作入口显式接收 ActorRuntime 或 ActorId；删除 player_actions.cpp 与隐式玩家包装，配置和存档结构不变。删除旧武器扫掠/盾面结果回调及对应 Godot 桥接，统一使用 nautilus_set_pose_sampler 采样挂点；原生专项测试也走真实几何执行器。原生无引擎数值基准仍保留；已注册采样器失败时不允许回退。C ABI 删除旧接口，须重编客户端。

## 本地多人原型

C++ 同星球合作用例覆盖独立资产和场景内会话。Godot 和网页均经多人宿主进入宇宙。见 [多人会话设计](docs/universe-design.md)。从仓库根目录运行以下命令。

```sh
cmake --preset dev
cmake --build --preset dev --target nautilus_local_players_test
ctest --preset dev -R nautilus.local_players -V
```
