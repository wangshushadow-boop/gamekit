# Nautilus 对象定义与动态调参

[配置目录](../config/)保留 11 份服务端规则和两份客户端配置。[definitions](../config/definitions/) 保存具体对象。增加已有机制支持的种类时，在相应集合追加定义、补全引用并重新打包。仅调整已有模板的参数可以在会话中提交。

## 配置归属

| 规则文件 | 全局规则 | 关联对象目录 |
| --- | --- | --- |
| [runtime](../config/runtime.yaml) | 登录、控制、断线、重生等待、调度、分级和网络预算 | [出生组](../config/definitions/spawns/spawns.yaml)由星球类型选择 |
| [motion](../config/motion.yaml) | 运动、碰撞、重力与空间索引 | 角色速度由属性和行为决定 |
| [behavior](../config/behavior.yaml) | 通用选敌、战术、跟随、搜索和交互 | [行为](../config/definitions/behaviors/profiles.yaml) |
| [progression](../config/progression.yaml) | 新建玩家的默认定义 ID | [玩家、怪物、NPC 与首领](../config/definitions/actors/) |
| [battle](../config/battle.yaml) | 动作准入、受击、伤害、投射物和几何 | [招式、动作集、装备能力与天生能力](../config/definitions/abilities/) |
| [items](../config/items.yaml) | 背包、物品用途、初始物资、消耗品和槽位 | [物品、穿戴规则、装备目录](../config/definitions/items/) |
| [world](../config/world.yaml) | 宇宙生成、初始家园、地表半径、资源恢复 | [星球类型、地形、气候和生态](../config/definitions/planets/) |
| [industry](../config/industry.yaml) | 建造工具和全局生产速度 | [建筑](../config/definitions/buildings/buildings.yaml)、[配方](../config/definitions/recipes/recipes.yaml) |
| [activities](../config/activities.yaml) | 分线、太空、室内和副本的实例布局 | [探索任务](../config/definitions/quests/quests.yaml)、[奖励掉落表](../config/definitions/loot/loot.yaml) |
| [trade](../config/trade.yaml) | 初始钱包、商店库存、报价、交易距离 | 报价引用库存物品 ID |
| [community](../config/community.yaml) | 领地和组织权限 | 星球所有权由世界目录记录 |
| [input](../config/input.yaml)、[presentation](../config/presentation.yaml) | 客户端输入、全局资源引用与外观 | 引擎按表现标识选择已有资源 |

所有文件采用 UTF-8 YAML，文档根版本 `schema_version` 为 1。每个字段写明中文含义、单位和必要限制。客户端两份文件采用带整行注释的 JSON 兼容 YAML。子模块的版本另行严格校验。

## 模板规则

一份定义文件包含 `schema_version` 和 `definitions` 序列。文件名对应调参集合名，业务读取的集合映射由 [config_document.cpp](../rules/config_document.cpp) 统一维护。新增一个已有类型的对象无需注册文件。新增一种业务集合要同时实现解析、引用校验和使用方。

- `id` 是稳定标识。角色的四份文件共享 ID 空间。星球类型和建筑使用正整数 ID。其他集合可分别使用相同的标识，通过显式引用关联。
- `extends` 只允许在同一类型集合单继承，可以引用后面声明的模板。映射递归合并，标量和数组整体覆盖。设置 `abstract: true` 的模板只参与继承，抽象标记不传给子模板。
- [解析器](../rules/definition_catalog.cpp)拒绝重复 ID、缺失父模板和循环继承。业务解析器检查展开后的字段、数值、引用与能力约束。模板展开在装配和变更阶段完成。
- 实例持有独立身份和状态。角色保存定义、阵营、生命、体力和生成状态。物品使用独立实例号。星球实例 ID 与星球类型 ID、外观预设、位置和所有权分开。

## 如何增加内容

1. **角色与 AI**　参照 [shell_guardian](../config/definitions/actors/bosses.yaml) 继承怪物并覆盖数值。用 `role` 表达身份，`appearance` 选择外观与碰撞预设，`behavior_id` 引用行为，`discovery` 指定图鉴项。追击行为需要 `innate_ability_id`。把角色 ID 写入出生组，选用定点坐标或随机数量，战术角色可配置穿戴和备用装备。未被引用的模板不会自行生成。
2. **物品与能力**　先在 `inventory.yaml` 定义物品，穿戴规则通过 `item_definition_id` 引用它。需要角色挂点时在 `gear.yaml` 配置同 ID 的表现、图标和几何。装备能力由 `weapons.yaml` 引用动作集，动作集引用具体动作。可以复用现有动画和能力。初始发放、商店、掉落或配方决定玩家怎样取得物品。
3. **星球**　在 [types.yaml](../config/definitions/planets/types.yaml) 添加稳定类型 ID，选择地形、气候、生态和出生组，设置外观预设与生成权重。按 ID 升序抽样，同种子和相同生成参数不受行序影响。权重为零时仅能指定创建。类型数量可扩展，当前已有四套地表表现。生态配置控制固定总量内的木石比例、树种和植被间隔。初始家园使用 `world.universe.home_type_id`。
4. **建筑与生产**　新增建筑时还需在 `presentation.yaml` 的 `buildings` 中绑定已有表现预设。建筑引用套件和生产配方，可以继承设施能力并复用配方。目录支持最多 1024 种建筑和 4096 个配方。套件即时制作，设施生产沿用单进单出。已入队的任务保留当时的配方和工作进度。
5. **探索与奖励**　角色收齐任务要求的图鉴项后自动结算。掉落表按权重选择一项，按角色和任务确定样本。满包时保存首次抽取的结果，背包变化后重新发放。已领取记录随角色转移和保存，每个任务仅结算一次。

## 在线修改

[宿主](../src/host/game_host.cpp)保留原始文档和已展开快照。一次提交修改一个源文件或一个节点。先重算受影响的集合及其子模板，在场景空闲时验证全部相关实例。验证失败不发布，客户端沿用已接受版本。查询错误用 `nautilus_tuning_error(ctx)`。

| 入口 | 调用示例 |
| --- | --- |
| 修改全局规则 | `nautilus_apply_section(ctx, "motion.movement.sprint_speed", "8.5", 0)` |
| 修改共有模板 | `nautilus_apply_section(ctx, "definitions.monsters[wildlife_base].attributes.max_health", "25", 0)` |
| 覆盖子模板的继承字段 | `nautilus_apply_section(ctx, "definitions.monsters[nautilus_beast].attributes.max_health", "28", 0)` |
| 调整行为或气候 | `definitions.profiles[hunt].chase_speed_mps`、`definitions.climates[forest].day_length_s` |
| 提交完整源文档 | `nautilus_apply_rules(ctx, staged_root, "config/definitions/planets/types.yaml", 1)` |

最后一个参数为 1 时仅校验，0 时应用。定义路径最外层方括号按 ID 定位，包括整数 ID。嵌套序列可以用从零开始的位置，例如 `definitions.loot[explorer_supply].entries[0].quantity`。显式覆盖继承字段后，该字段不再跟随父模板，删除覆盖需重新提交源文件。其他字段继续继承。

## 网页配置管理 W0–W7

[独立网页工具](../../../tools/config-editor/README.md)统一管理游戏规则、对象定义和两端表现。Windows 开发机双击[启动脚本](../../../scripts/run_nautilus_config.cmd)。游戏内不再提供开发调参窗口。普通玩家的个人按键设置仍由客户端保存。

| 阶段 | 职责与入口 |
| --- | --- |
| W0–W1 | [目录和生效提示](../../../tools/config-editor/catalog.py)、[字段、引用和模板来源](../../../tools/config-editor/documents.py)、[原文编辑](../../../tools/config-editor/yaml_edit.py)与引擎 UI 分离。通用模块只消费业务层校验后的参数。 |
| W2 | [管理工具](../../../tools/config-editor/server.py)提供带令牌的同源 HTTP 接口。[本机管理通道](../server/admin/channel.hpp)验证系统账户，宿主在收回场景写权限后执行请求。 |
| W3–W4 | [浏览器界面](../../../tools/config-editor/web/index.html)展示分类、中文说明、继承来源与引用选项，支持可视化编辑和源码草稿。 |
| W5 | 在线提交先检查版本，再经[会话规则](../server/live_rules.hpp)校验和发布。保存到项目仅在本机开发模式开放，调用[离线装配校验器](../server/admin/check_config.cpp)。 |
| W6–W7 | [Godot](../../../engines/godot/nautilus/project/lan/live_rules.gd) 和 [Three.js](../../../engines/threejs/nautilus/live-rules.mjs) 消费服务端发来的生效版本。协议升级到 6，删除玩家连接的调参命令及上行分片。客户端和服务端须一起更新。 |

浏览器提交单份 UTF-8 原文，最大 96 KiB。服务端下发的全部原文合计最多 320 KiB。首次加入、切换场景和重连时下发完整文档，之后按版本发送变化的文件。会话应用与项目保存分开操作，运行时提交不会自动写回仓库。下表也适用于网页操作。

| 生效时机 | 示例和边界 |
| --- | --- |
| 后续计算 | 行为数值、角色属性、交易价格、气候、交互距离和生产倍率。已采集资源保留当前倒计时 |
| 校验后应用 | 容量必须容纳已有库存。更换战斗定义需等攻击、投射物、持续防御与换装结束后再提交 |
| 后续生成 | 初始物资、地形、静态障碍、生态和出生组。已有地表从生成快照恢复 |
| 重建会话或创建世界 | 增删或重排定义、改变角色行为算法与能力结构。宇宙目录参数、类型权重和副本布局作用于新世界 |

世界存档版本为 **22**。旧版本拒绝读取，不自动迁移或删除。持久化的定义 ID 不应复用，读取存档时必须提供匹配的对象目录。服务端会话调参不会自动改写发行默认值，需跨重启保留规则时应部署对应 YAML。

## 代码边界与验证

E0–E1 由 Nautilus 维护源文件、继承、引用和宿主快照。E2–E5 业务系统按定义组合通用模块的公开接口。Character、Inventory、Equipment、Ability、Spawn、Objective、Loot、Production 等模块负责数值、事务和算法。客户端负责输入、资源和表现。基础模块无需识别游戏目录、具体物种或星球。

E6–E7 使用 `cmake --preset dev`、`cmake --build --preset dev`、`ctest --preset dev --output-on-failure`。重点用例包括 [继承与快照](../tests/definition_catalog_test.cpp)、[动态装备](../tests/dynamic_gear_test.cpp)、[角色](../tests/combatants_test.cpp)、[星球](../tests/planet_test.cpp)、[工业](../tests/home_facility_test.cpp)、[探索奖励](../tests/quest_test.cpp) 和 [在线发布](../tests/config_test.cpp)。真实联机验证见 [WebRTC 复测](g1.md#复测)。

### 2026-12-13 本地验收

业务提交 `21ae9c4`。WSL2 Ubuntu，GCC 13.3，CMake 3.28.3。两套构建均用 8 个并行任务，CTest 用 6 个并行任务。以下为本机结果，未触发远端 CI。

| 构建 | 全仓 CTest | Nautilus |
| --- | --- | --- |
| `cmake --preset dev`，Debug | 157/157 | 34/34 |
| `build/g1-physics`，Release，含 Jolt、SQLite 和 WebRTC 服务端 | 167/167 | 42/42 |

沿用 [G1 的本机依赖与命令](g1.md#复测)，完整 `lan_test.py` 通过。管理员修改抽象父模板时，在线玩家与迟加入玩家均收到当前文档。服务端拒绝无权修改，非法变更不会推进版本。

- `nautilus_scene_stress DATA 2 16 150 2 0 1` 使用 Jolt、2 个实例和 32 名玩家。完成 300/300 个实例步，核对 4800 条移动确认和 64 次迁移。
- `rtc_stress.py` 连接 64 个客户端、8 个实例、4 类场景。移动确认 64/64，资产往返 64/64，断连 0。
- Godot 4.7.2 无界面测试验证嵌套目录和暂存覆盖。Linux 原生扩展用已有 godot-cpp 和开启位置无关代码的 FlatBuffers 25.2.10 链接通过。未执行新版桌面客户端和浏览器联合画面验收。

### W0–W7 网页配置工具验收

2026-12-13，WSL2 Ubuntu。Debug CTest 157 项、含 Jolt 和 WebRTC 的 Release CTest 167 项全部通过。完整 `lan_test.py` 验证两个玩家的配置增量、迟加入、太空重连、过期版本和非法变更。独立工具的 26 项 Python 测试和 8 项网页模型测试通过。

Windows Edge 无头模式连接临时游戏世界，在网页编辑器调整冲刺速度，分别应用到会话和保存到项目副本，重载后读取一致。另检查了手机宽度布局和首领继承字段修改。Godot 使用 4.7.2 无头测试，Three.js 使用配置、键位和镜头测试。未执行 Windows 导出及两个引擎的联合画面测试。
