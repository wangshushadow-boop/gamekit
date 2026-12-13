# Nautilus 对象定义与配置

[设计总览](README.md) · [业务模块与接口](business-modules.md)

[全局规则](../config/)定义各系统共用的参数，[对象目录](../config/definitions/)定义角色、物品、星球等具体种类。游戏业务层负责模板展开、引用校验和规则快照。通用模块只接收经过校验的参数，客户端负责输入和表现。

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

一份定义文件包含 `schema_version` 和 `definitions` 序列。文件名对应调参集合名，业务读取的集合映射由 [config_document.cpp](../rules/config_document.cpp) 统一维护。同类对象共享集合和校验规则。

- `id` 是稳定标识。角色的四份文件共享 ID 空间。星球类型和建筑使用正整数 ID。其他集合可分别使用相同的标识，通过显式引用关联。
- `extends` 只允许在同一类型集合单继承，可以引用后面声明的模板。映射递归合并，标量和数组整体覆盖。设置 `abstract: true` 的模板只参与继承，抽象标记不传给子模板。
- [解析器](../rules/definition_catalog.cpp)拒绝重复 ID、缺失父模板和循环继承。业务解析器检查展开后的字段、数值、引用与能力约束。模板展开在装配和变更阶段完成。
- 实例持有独立身份和状态。角色保存定义、阵营、生命、体力和生成状态。物品使用独立实例号。星球实例 ID 与星球类型 ID、外观预设、位置和所有权分开。

## 对象之间的引用

### 角色、行为与出生组

角色的 `role` 表达身份，`appearance` 选择外观与碰撞预设，`behavior_id` 引用行为，`discovery` 指定图鉴项。追击行为要求角色具备 `innate_ability_id`。例如 [shell_guardian](../config/definitions/actors/bosses.yaml) 继承怪物模板并覆盖数值。

出生组通过角色 ID 选择生成对象，按定点坐标或随机数量生成。战术角色可携带穿戴装备和备用装备。仅定义模板不会产生场景实体。

### 物品与能力

[物品目录](../config/definitions/items/)定义可持有的物品。穿戴规则通过 `item_definition_id` 引用物品，挂点、图标和几何使用同一物品 ID。装备能力引用动作集，动作集再引用具体动作。初始发放、商店、掉落和配方决定物品来源。

### 星球与生态

[星球类型](../config/definitions/planets/types.yaml)组合地形、气候、生态、出生组、外观预设和生成权重。生成时按类型 ID 升序抽样，相同种子和生成参数下，调整定义顺序不改变抽样结果。权重为零的类型仅可指定创建。初始家园由 `world.universe.home_type_id` 指定。

生态配置决定资源总量中的木石比例、树种和植被间隔。星球实例保存生成结果，各星球独立计算天气。

### 建筑与生产

建筑引用套件和生产配方，可继承设施能力、复用配方。表现配置中的 `buildings` 将建筑关联到外观预设。目录上限为 1024 种建筑和 4096 个配方。套件即时制作，设施配方限定单输入、单输出。已入队任务保留原配方和工作进度。

### 探索与奖励

角色收齐任务要求的图鉴项后自动结算。掉落表按权重选取一项，随机样本由角色和任务决定。满包时保留首次抽取结果，背包变化后再次尝试发放。领取记录随角色旅行和存档，每个任务仅结算一次。

## 在线变更与生效范围

[宿主](../src/host/game_host.cpp)保留原始文档与展开后的快照。一次变更以单个源文件或节点为单位。定义路径按 ID 定位对象，嵌套序列按从零开始的下标定位。子模板显式覆盖的字段独立于父模板，移除覆盖后恢复继承。

- **权限**　管理请求通过本机管理通道校验系统账户。普通玩家连接只接收生效版本，个人键位由客户端保存。
- **校验**　宿主核对版本，重算受影响的集合与子模板，收回场景写入权后校验相关实例。仅校验的请求不发布。发生冲突或校验失败时，服务端和客户端沿用原版本。
- **同步**　[会话规则](../server/live_rules.hpp)限制单份提交最多 96 KiB，下发文档合计最多 320 KiB。首次加入、切换场景和重连时下发完整文档，此后按版本同步变化的文件。
- **持久化**　会话变更不会自动写回项目 YAML。存档按稳定 ID 引用定义，恢复时要求对象目录匹配，已持久化的 ID 不得挪作他用。世界存档的版本约束见[资产回执与持久化](README.md#资产回执与持久化)。

| 生效时机 | 示例和边界 |
| --- | --- |
| 后续计算 | 行为数值、角色属性、交易价格、气候、交互距离和生产倍率。已采集资源保留当前倒计时 |
| 校验后应用 | 容量必须容纳已有库存。更换战斗定义需等攻击、投射物、持续防御与换装结束后再提交 |
| 后续生成 | 初始物资、地形、静态障碍、生态和出生组。已有地表从生成快照恢复 |
| 重建会话或创建世界 | 增删或重排定义、改变角色行为算法与能力结构。宇宙目录参数、类型权重和副本布局作用于新世界 |
