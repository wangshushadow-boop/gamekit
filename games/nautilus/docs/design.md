# Nautilus 业务实现与接口

本文说明当前 C++ 实现。[游戏设计](game-design.md)记录目标与候选能力，[宇宙与场景](universe-design.md)说明实例调度、旅行、权限和存档，[联机文档](lan.md)说明网络协议与客户端预测。

## 调用边界

游戏宿主 `GameHost` 管理世界目录、全局时间、组织和角色驻留关系。`SceneManager` 调度独立的 `SceneRuntime`。地表实例装配角色、物理、战斗与家园系统，太空、室内和副本使用直角坐标场景。业务系统通过公开接口组合[通用模块](../../../modules/README.md)，不持有引擎对象，也不反向调用 `Game`。

### 本地 C ABI

以下列出常用入口，参数、结构布局、错误码和缓冲区约定以[公开头文件](../include/nautilus/nautilus_api.h)为准。本地调用按会话串行执行，返回的快照按值读取。联机客户端通过[网络协议](../network/game.fbs)向宿主提交意图，最终结果由服务端发布。

| 用途 | 代表接口 |
| --- | --- |
| 会话与旅行 | `nautilus_create_universe`、`nautilus_travel`、`nautilus_destroy` |
| 输入与固定步 | `nautilus_submit_input`、`nautilus_submit_motion`、`nautilus_update`、`nautilus_pause` |
| 世界与地表 | `nautilus_get_universe`、`nautilus_get_planets`、`nautilus_get_terrain`、`nautilus_get_resources`、`nautilus_get_weather` |
| 角色与事件 | `nautilus_get_snapshot`、`nautilus_get_combat_actors`、`nautilus_read_events` |
| 物品与属性 | `nautilus_get_player_attributes`、`nautilus_get_player_inventory`、`nautilus_get_gear_info`、`nautilus_get_instance_quickbar` |
| 家园与交易 | `nautilus_get_shop`、`nautilus_get_home`、`nautilus_get_buildings`、`nautilus_get_building_access` |
| 本地捕获与恢复 | `nautilus_capture_save`、`nautilus_restore_universe` |

### 状态归属

| 所有者 | 写入范围 |
| --- | --- |
| ActorWorld、CharacterDomain | 场景内运行角色、控制权与组件，角色域内的持久记录和属性 |
| ActorLifecycleSystem | 协调角色创建、生成与重生，角色记录仍由所属世界和角色域管理 |
| SpatialSystem、MovementSystem | 派生空间索引与障碍缓存，实际运动与接触反馈 |
| ActionSystem、CombatSystem | 动作准入和时间线推进，战斗规则、随机流与命中事件 |
| WorldSystem、ConstructionSystem | 地表资源、果丛、探索进度、建筑、权限、仓储、生产及冷却 |
| InventorySystem、EconomySystem | 物品和穿戴关系，钱包和交易结算 |
| PlayerAssetsSystem | 快捷栏、换装准入、库存只读视图缓存，以及跨系统交易协调 |
| EnvironmentSystem、SessionEvents | 星球时间与天气采样，有界事件队列 |
| Game、SessionPersistence | 系统装配、输入分发、固定步、快照投影，以及跨领域捕获与候选恢复 |

## 业务层 ECS

星球场景和预测各自拥有独立的 `ActorWorld`。世界复用 `gamekit::actor::Registry` 持有角色行，组件查询直接访问原存储。只需要位置和控制权的直角坐标场景使用更小的居民记录。引擎和持久化层读取快照，不保存组件指针。

- `component<C>(id)` 在实体不存在或组件不可用时返回空指针。`each<C...>` 按槽位遍历同时具备这些组件的角色。玩家接管后，AI 查询跳过该角色，恢复 AI 控制时可继续使用原状态。
- 跨帧保存 ID。遍历期间推迟插入、删除和整批恢复。原位重生会立即使旧 ID 与当前行的借用失效。角色域持有持久数据，场景在驻留期间绑定对应记录。
- 固定步先统一处理输入、换装与行为，再刷新碰撞，推进全部角色运动后结算能力。轮换执行顺序时仍按实际槽位读取运动结果。本地预测只推进指定 ID，其他角色保留为只读目标。找不到指定 ID 时跳过该步。
- `rules/` 负责解析和验证规则。`ecs/world/apply_rules.cpp` 负责将新规则应用到场景和活动组件。

这里的 `ActorId` 标识场景内的运行角色。受控角色重生时应重新查询运行记录。跨场景使用[全局实体编号](universe-design.md#实体身份与写入权)，角色旅行或玩家重生不会因此创建第二份持久资产。

## 动作与战斗

### 输入到结算

1. 玩家输入和 AI 意图经 `ActorCommand`、`AbilityRequest` 进入同一条执行路径。`WeaponSystem` 按主次通道选择有效能力来源，优先级相同时主手优先。双手占用暂时禁用副手能力，保留穿戴关系。空手也可执行自身动作。
2. `ActionQueries` 提供只读标签与准入结果。`AbilityActions` 处理装备与自身能力，`LocomotionActions` 处理跳跃、闪避，`EquipmentActions` 处理换装申请及时间线中点的装备事务。它们由 `ActionSystem` 调度，角色体力仍由 Character 持有。
3. 全身与换装各有时间线，默认互斥。动作标签随实例结束或取消而撤销。按下、释放和缓存关联原通道与物品实例。准备阶段检查条件，正式启动时才按计划扣除体力。逐招取消窗口和单槽缓冲共同决定后续输入，闪避可优先替换攻击缓存。
4. `ActorSimulation` 将普通移动、接敌、闪避、动作位移和外力交给 `step_motion` 仲裁。每个固定步每个角色最多提交一次 `MotionStep`。接敌冻结攻击时钟，手动移动可取消接敌和后续连击。运动域返回实际位移与接触结果。
5. `CombatExecutor` 在动作有效区间执行接触查询与效果请求。`CombatSystem` 结算命中和伤害，角色域提交生命值变化。采集走世界交互，资源失效不会改为攻击。持续格挡和瞄准使用同一持续能力状态，结束时清除。

### 指向、几何与反馈

- [世界查询](../ecs/world/world_query.cpp)读取目标、资源和遮挡事实。锁定时只尝试指定目标。辅助选敌同时考虑距离、高差、视线和方向。采集工具优先检查前方可用资源，实际接触时再次校验。
- 准心输入使用镜头射线。准备和前摇可跟随目标，进入有效段后保留方向。持续瞄准和蓄力实时更新，释放时使用当时的目标点。动作结束清除本次指向。
- [战斗几何](../templates/combat/geometry.yaml)定义米制受击体、装备挂点与接触相位。同步接口 `nautilus_set_pose_sampler` 只提供挂点变换。联机宿主读取导出的姿态表。C++ 负责接触、遮挡、去重和结算，已注册采样器失败时报告错误。原生无骨骼测试可单独使用数值参考路径。
- 动作硬直、定时无敌和霸体等按状态规则推进。击退与韧性保存在角色运行时。客户端读取事件驱动镜头、受击姿势、音效与特效。Godot F9 可对照接触轨迹与结算结果。姿态表离散采样和跨引擎骨架导入存在误差，需用真实资源验收。

### 场景运动与地表碰撞

共享运动状态使用场景局部三维参考系。地表适配器处理径向重力、高度、坡度和支撑。跳跃需要场景提供支撑与起跳轴，角色能力不直接依赖 Jolt。动作规则与[地表物理](jolt-platform.md)分别确定能否执行动作和实际能移动多远。

住宅、台阶、围栏、资源和设施参与地表通行判断。活着的角色在高度重叠时互相阻挡，斜向接触可侧滑。摆放建筑和移动共用地表空间事实。采集进入冷却不会自动删除障碍。建筑变更后需刷新碰撞和空间查询。实际几何使用简化碰撞体，模型渲染细节不决定通行。

### NPC 与生态

- `NpcSystem` 从只读 `AbilityOptions` 比较当前与候选装备，按[战斗决策规则](../templates/ai/combat.yaml)评估距离、时序、体力和机会。蓄力期间失去目标或视线时可取消。NPC 不另行推进能力时钟。
- 居民与掠夺者互为敌对，野生动物保留各自的生态行为。受击时附近同阵营成员可支援，支援不连锁。丢失视线后先调查最后目击点，再尝试局部搜索。可共享新线索，超时后归巢或重新选敌。局部避障无法保证全局可达。
- [世界参数](../world.yaml)中的 `enemy_assist_range_m`、`enemy_search_duration_s`、`enemy_search_radius_m` 控制支援半径、搜索时长和搜索范围。数量由出生配置与合法落点共同决定。
- 天气由星球种子、编号、气候模板和宇宙模拟时间决定。干湿季改变天气权重。游戏换算生长倍率后交给 Growth 推进，局部降水的画面不改变星球级生态。Interaction 选择采果和喂养目标，Reputation 记录好感度，Objective 记录图鉴进度。

## 背包、装备与家园

新角色按配置领取初始物资，旅行和恢复不重复发放。背包数量、格数、单包重量上限来自 [world.yaml](../world.yaml)。默认三个背包，每包 30 格。物品可以移动、交换或部分合并。采集与购买优先尝试已有同种物品的包，制作和出售可从多个包取料。

Inventory 持有实物，Equipment 维护穿戴关系，快捷栏引用具体物品实例。穿戴、卸下和换装由组合层协调。换下的装备可以回到来源格，错误槽位或无效实例不改变归属。界面读取实际槽位、物品、属性和钱包快照，按库存版本刷新。

新增装备时在[装备目录](../templates/equipment/catalog.yaml)登记定义、物品与装备模板、外观和图标。手持装备在[能力绑定](../templates/combat/weapons.yaml)中声明通道及动作集。新外观还需[表现配置](../config/gear_visual.yaml)。游戏规则按定义和能力执行，避免按单件装备增加代码分支。

家园设施的摆放由游戏提供球面距离、障碍和地形结论，Placement 检查占地。游戏复核权限并提交物料和建筑变更。详见[资产、建造和生产](universe-design.md#资产建造和生产)。

## 配置与调试

| 入口 | 负责的内容 |
| --- | --- |
| [宇宙](../templates/universe.yaml)、[星球](../templates/planet/)、[气候](../templates/climate/) | 目录与所有权、地表生成、昼夜及天气 |
| [动作策略](../templates/action/)、[状态效果](../templates/status/effects.yaml) | 动作分组、互斥、标签、反应与持续时间 |
| [战斗配置](../templates/combat/) | 角色、动作集、逐招时序、固有能力、持有装备的能力及几何 |
| [家园目录](../templates/home/catalog.yaml) | 套件、仓储、生产、配方与升级 |
| [性能](../templates/performance.yaml)、[分级](../templates/lod.yaml)、[网络订阅](../templates/network_interest.yaml) | 空间网格、错峰调度、模拟与表现预算、订阅范围与发送预算 |

配置按 UTF-8 YAML 加载，版本仅用于严格校验。启动时校验引用并构建运行规则。Godot F8 区分编辑草稿、应用到当前会话和写回文件。候选配置须通过校验，活动动作结束前不能替换相关招式定义。地形、初始物资和容器布局属于创建期配置。F7 显示模拟和表现预算，原生固定步基准命令见[本地验证](../README.md#本地验证)。

## 回归与基准

在仓库根目录执行 `ctest --preset dev -R nautilus` 可覆盖当前构建注册的游戏测试。按下列名称可筛选具体用例，其中物理与服务端测试依赖相应的构建选项。

| 范围 | 代表用例 |
| --- | --- |
| 组件、控制权、固定步与场景隔离 | `nautilus.actor_world`、`nautilus.actor_runtime`、`nautilus.actor_simulation`、`nautilus.scene_ownership` |
| 能力、状态、战斗与动作反馈 | `nautilus.abilities`、`nautilus.state_controller`、`nautilus.shared_combat`、`nautilus.combat_geometry`、`nautilus.combat_feedback` |
| 装备、库存与设施 | `nautilus.dynamic_gear`、`nautilus.inventory_revision`、`nautilus.warehouse_actions`、`nautilus.home_facilities` |
| 预测与系统边界 | `nautilus.motion_prediction`、`nautilus.motion_policy`、`nautilus.system_boundaries`、`nautilus.c_api` |
| 空间、调度与分级 | `nautilus.spatial_index`、`nautilus.scheduler`、`nautilus.lod`、`nautilus.interest` |

### 历史记录

以下结果只对应当时的测试环境。早期 P6 的 CI 记录包括 38/38 项原生测试与 WASM 冒烟通过，以及 500 NPC 平均固定步约 0.0159 ms。该记录缺少完整的环境和复测命令，不作为当前性能基线。

2026-12-13 对 `21d0528` 运行根工程回归。Windows 使用启用 Jolt 的 Release 构建，`cmake --build build/modules-verify -j 12` 和 `ctest --test-dir build/modules-verify -j 5` 通过 121/121。WSL Ubuntu 使用 GCC 13.3、Debug 和关闭物理的 `dev` 预设，`cmake --preset dev`、`cmake --build --preset dev -j 12` 和 `ctest --preset dev -j 5` 通过 115/115。两套结果均不含完整联网服务端和引擎客户端。

2026-12-13 在 Windows、Intel Core Ultra 9 285K、MSVC 19.38 Release 下，以 `5d2d638` 为基线，在仓库根目录分别运行以下两条命令。两轮共比较 15 组场景，所有非计时列逐项一致。下表为单次运行的固定步耗时，单位为毫秒。

```powershell
$dir = 'build/modules-verify/games/nautilus'
& "$dir/nautilus_performance_benchmark.exe" "$dir/data"
& "$dir/nautilus_performance_benchmark.exe" "$dir/data" --combatants
```

| 场景 | 平均值（前 → 后） | P95（前 → 后） | P99（前 → 后） |
| --- | --- | --- | --- |
| 500 NPC，p6 | 4.249 → 4.296 | 4.702 → 4.802 | 5.032 → 5.383 |
| 100 武装 NPC | 1.976 → 2.010 | 2.677 → 2.665 | 3.070 → 2.946 |

早期能力组合回归在 `cc0b64d` 上通过原生 44/44、WASM 冒烟、既有性能基准与 Godot 桥接编译。该次浏览器镜头断言失败，Godot 场景资源返回 HTTP 403。后续的[客户端与场景复测](scene-stress.md)按日期记录各自的验证范围。
