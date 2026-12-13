# Nautilus 配置目录

通过[网页配置工具](../../../tools/config-editor/README.md)可以搜索和修改下列文件，也可以调整 Godot 与 Three.js 的客户端参数。Windows 开发机可双击[配置工具启动脚本](../../../scripts/windows/run_nautilus_config.cmd)。

修改全局规则或客户端默认值，从根目录找起。新增一种角色、物品或星球，先看 `definitions/` 下对应的业务目录。每个文件名都可以点击，字段的单位、范围和约束见 YAML 内的中文注释。

## 根目录

### 服务端规则

| 文件 | 主要用途 | 关联配置 |
| --- | --- | --- |
| [activities.yaml](activities.yaml) | 设置单实例在线人数上限、公共分线、太空、室内和副本数量，以及首领排期、贡献门槛和主城娱乐费。 | 探索任务目标在 `definitions/quests/` 中定义。 |
| [battle.yaml](battle.yaml) | 规定执行动作的条件、受击与伤害结算规则、近战判定和投射物参数。 | 单个招式和装备能力见 `definitions/abilities/`。 |
| [behavior.yaml](behavior.yaml) | 调整 AI 通用的感知、选敌、战术、跟随、觅食、搜索和交互距离。 | 具体角色通过 `behavior_id` 选择 `definitions/behaviors/` 中的行为。 |
| [community.yaml](community.yaml) | 设置购星价格与持有上限、安全声明等待期、警队响应和组织权限，控制认领、迁居、放弃和转让。 | 购星保留原星球，主动迁居释放原家园。已受理的出警任务保留当时的警力与抵达时间。 |
| [industry.yaml](industry.yaml) | 指定建造工具和全局生产速度倍率。 | 工具引用物品 ID，单个配方的耗时见 `definitions/recipes/`。 |
| [items.yaml](items.yaml) | 设置背包容量、初始物资、默认主手、物品用途、消耗品效果和装备槽位。 | 具体物品和穿戴属性见 `definitions/items/`。 |
| [motion.yaml](motion.yaml) | 调整冲刺、闪避、跳跃等移动参数，以及重力、碰撞和空间索引。 | 个体属性见 `definitions/actors/`，追击速度见 `definitions/behaviors/`。 |
| [progression.yaml](progression.yaml) | 用 `player_definition_id` 指定新玩家采用的角色模板。 | 默认引用 `players.yaml` 中的 `nautilus_player`。 |
| [runtime.yaml](runtime.yaml) | 管理登录、角色控制、断线、重生等待、模拟调度、远近分级和网络同步预算。 | 星球上生成哪些角色由 `definitions/spawns/` 决定。 |
| [trade.yaml](trade.yaml) | 设置玩家和商人初始资金、商店库存、买卖报价及交易距离。 | 商品通过物品 ID 关联 `inventory.yaml`。 |
| [world.yaml](world.yaml) | 设置宇宙种子、星区生成、初始家园类型、地表半径和资源恢复时间。 | `universe.home_type_id` 引用 `definitions/planets/types.yaml` 中的类型 ID。 |

### 客户端配置

这两份文件使用兼容 JSON 的 YAML 写法，中文注释独占一行。

| 文件 | 主要用途 |
| --- | --- |
| [input.yaml](input.yaml) | 定义网页客户端各操作的中文名称和默认按键。每个操作最多绑定两个键，多个操作不能共用同一个键。 |
| [presentation.yaml](presentation.yaml) | 引用全局美术资源，配置建筑表现预设和装备外观、尺寸及朝向。新增建筑时要为建筑 ID 补齐表现映射。 |

## `definitions/` 对象定义

每份文件的 `definitions` 列表可以容纳多个同类对象。增加同类对象时，在对应文件中追加一个具有稳定 `id` 的条目。用 `extends` 继承同一集合中的一个父模板，映射逐层合并，数组和标量整体替换。标记为 `abstract: true` 的模板只供继承。

### `definitions/abilities/` 动作与能力

| 文件 | 主要用途 |
| --- | --- |
| [actions.yaml](definitions/abilities/actions.yaml) | 定义单个招式的时序、体力消耗、伤害倍率、标签限制和连招衔接。 |
| [innate.yaml](definitions/abilities/innate.yaml) | 定义角色自身的能力，如野兽冲撞的持续时间、恢复时间和接触范围。角色通过 `innate_ability_id` 引用。 |
| [movesets.yaml](definitions/abilities/movesets.yaml) | 用 `primary` 和 `heavy` 引用招式，组合为动作集，并指定命中方式和采集能力。 |
| [weapons.yaml](definitions/abilities/weapons.yaml) | 为装备或徒手状态配置攻击、防御、操作绑定和副手占用。攻击能力通过 `moveset` 选择动作集。 |

### `definitions/actors/` 角色

四份文件共享角色 ID，允许跨文件继承。新玩家由 `progression.yaml` 指定，其他角色需要加入出生组才会随星球生成。

| 文件 | 主要用途 |
| --- | --- |
| [bosses.yaml](definitions/actors/bosses.yaml) | 定义首领。硬壳守卫 `shell_guardian` 继承 `nautilus_beast`，覆盖属性、阵营和守卫行为。 |
| [monsters.yaml](definitions/actors/monsters.yaml) | 定义野生动物共用模板 `wildlife_base`，以及绒耳兔、野兽等种类的属性、外观、行为和天生能力。 |
| [npcs.yaml](definitions/actors/npcs.yaml) | 定义非玩家角色的身份、阵营和属性。掠夺者的初始装备由出生组分配。居民和治安员分别用于岗位和增援实体。 |
| [players.yaml](definitions/actors/players.yaml) | 提供所有角色共用的抽象模板 `actor_base`，并定义默认玩家 `nautilus_player` 的初始属性和资源。 |

### `definitions/behaviors/` 行为

[profiles.yaml](definitions/behaviors/profiles.yaml) 为角色提供可复用的巡逻、觅食、追击、守卫和待机行为。每种行为选择算法并配置相应参数。例如 `defend` 继承 `hunt`，缩小警戒范围并提高追击速度。

### `definitions/buildings/` 建筑

[buildings.yaml](definitions/buildings/buildings.yaml) 定义建筑的数字 ID、名称、建造套件、占地半径、升级消耗和等级上限。`housing` 为住宅提供床位，`planetary_engine` 让建筑接入行星工程，`power_output` 指定发电厂每期供能上限，零表示不发电。三种功能与仓储、生产能力互斥，切换功能需重建会话。建筑编号 6 使用 `nautilus_engine_kit` 配方制作 `nautilus_engine` 套件。

在地块建设中，发电厂（7）每期消耗一件木材，供应 10 单位能量。冶炼厂（10）与砖窑（11）各用三件石料，分别产出三件金属和三块砖。建造砖混住宅（9）每个构件各用一件金属和砖块，军工厂（8）每个构件各用两件。军工厂每批投入两件木材，产出一个补给箱。生产需要当期的居民排班、供电和运力，操作示例见[购星与建设场景](../tests/scenarios/planet_construction_test.cpp)。

### `definitions/items/` 物品与装备

| 文件 | 主要用途 |
| --- | --- |
| [equipment.yaml](definitions/items/equipment.yaml) | 定义穿戴规则。通过 `item_definition_id` 指向物品，指定穿戴槽位和装备后的属性修正。 |
| [gear.yaml](definitions/items/gear.yaml) | 用与物品相同的 ID 关联装备外观、图标和几何预设，并标记是否初始发放、是否自动穿戴。 |
| [inventory.yaml](definitions/items/inventory.yaml) | 登记物品 ID、名称、类别、重量和堆叠上限。新增材料、消耗品或装备时先在这里定义。 |

### `definitions/loot/` 奖励

[loot.yaml](definitions/loot/loot.yaml) 定义可复用的奖励表。每项指定物品、数量和权重，结算时按权重抽取其中一项。任务通过 `loot_id` 选择奖励表。

### `definitions/planets/` 星球

| 文件 | 主要用途 |
| --- | --- |
| [types.yaml](definitions/planets/types.yaml) | 组合地形、气候、生态和出生组，指定外观预设与随机生成权重。类型 ID 可供多颗星球共用，权重为零时只能指定创建。 |
| [terrain.yaml](definitions/planets/terrain.yaml) | 用山峰高度、水位和河道宽度控制首次生成的地表起伏与水系。 |
| [climates.yaml](definitions/planets/climates.yaml) | 定义昼夜周期、温度范围和天气规则。多个星球类型可以引用同一套气候。 |
| [ecosystems.yaml](definitions/planets/ecosystems.yaml) | 设置固定资源总量中的木材节点数量、树种及植被分布间隔，影响地表首次生成时的资源与景观。 |

### `definitions/quests/` 任务

[quests.yaml](definitions/quests/quests.yaml) 定义一次性探索任务。`discoveries` 列出需要收集的图鉴项，集齐后自动按 `loot_id` 结算。例如 `explorer` 要求发现木材、石头和水，奖励来自 `explorer_supply`。

### `definitions/recipes/` 配方

[recipes.yaml](definitions/recipes/recipes.yaml) 定义制作所需的物品、产物和耗时 `duration_ms`。建筑套件即时制作，设施生产使用单种输入和单种输出。全局生产倍率由根目录的 `industry.yaml` 控制。

### `definitions/spawns/` 出生组

[spawns.yaml](definitions/spawns/spawns.yaml) 按组列出非玩家角色。每条记录用 `definition_id` 选择角色，用坐标指定位置或用 `count` 指定随机生成数量，还可设置阵营、初始装备、备用装备和伙伴标记。

当前森林、海洋、沙漠和冰雪星球共用 `frontier` 出生组。若只想让某个首领出现在冰雪星球，先新增一个包含该首领的出生组，再把 `types.yaml` 中冰雪星球的 `spawns` 改为新组 ID。已有地表保留创建时的生成结果。

## 修改与生效

所有文件使用 UTF-8，根字段 `schema_version` 当前为 `1`。调整已有定义的数值可通过运行时接口提交，在线修改不会写回 YAML。新增或删除定义需要重新打包并重建会话。具体接口、校验规则和生效时机见[对象定义与动态调参](../docs/configuration.md)。
