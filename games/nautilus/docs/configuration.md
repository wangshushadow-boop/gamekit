# Nautilus 配置与动态调参

业务配置放在 [config](../config/) 下，每个已接入的大类一份 UTF-8 YAML。根节点的 `schema_version` 固定为 1。子模块模板若有独立格式版本，继续按模块的版本严格校验。新字段写清中文含义、单位、范围和生效条件。

## 配置归属

| 文件 | 节点与用途 |
| --- | --- |
| [runtime](../config/runtime.yaml) | actor 登录和离线策略，spawn.population 初始种群，spawn.actors 人形角色生成列表，simulation 调度，significance 分级，interest 联机订阅和预算 |
| [motion](../config/motion.yaml) | movement 移动和翻滚，physics 重力与地表碰撞尺寸，spatial 索引 |
| [behavior](../config/behavior.yaml) | ai 选敌、战术、搜索、跟随和觅食，interaction 交互距离 |
| [battle](../config/battle.yaml) | action 动作准入，ability 招式、连击与天生能力，combat 战斗数值、武器、投射物、几何，status_effect 受击策略 |
| [progression](../config/progression.yaml) | character 玩家、绒耳兔、壳角兽属性与资源规则 |
| [world](../config/world.yaml) | universe 宇宙生成，environment 星球半径，terrain 地形，weather 气候，growth 资源再生 |
| [industry](../config/industry.yaml) | construction 建筑目录、设施和配方，production 生产队列调速 |
| [items](../config/items.yaml) | inventory 物品、消耗品、背包和初始物资，equipment 槽位、穿戴定义和装备目录 |
| [trade](../config/trade.yaml) | economy 钱包、商店初始库存、报价、交互范围 |
| [activities](../config/activities.yaml) | instance 新世界的分线、太空、室内和副本布局 |
| [community](../config/community.yaml) | territory 星球归属，organization 新成员默认权限 |
| [input](../config/input.yaml) | 网页默认按键，玩家自定义绑定由客户端保存 |
| [presentation](../config/presentation.yaml) | assets 引用全局资源，equipment 指定装备表现，由引擎解释 |

同一件装备的库存属性与穿戴修正分别维护，使用物品 ID 连接。装备目录只保存表现、几何、初始发放和穿戴所需的引用。模块示例不进入游戏包。输入与表现采用带整行注释的 JSON 兼容 YAML，服务端不把它们加载为模拟规则。

## 读取和发布

[配置文档](../rules/config_document.cpp)负责路径和文档结构。游戏组装各子模块的类型化配置，[公共模拟参数](../rules/config.cpp)在装配时汇总。模块的独立文件入口和游戏读取的节点共用解析与校验逻辑。固定步中直接使用已经验证的运行参数。

- 整类修改使用 `nautilus_apply_rules(ctx, staged_root, "config/motion.yaml", validate_only)`。暂存根目录下提供这份文件，未提交的大类沿用宿主已发布的快照。
- 节点修改使用 `nautilus_apply_section(ctx, "motion.movement.sprint_speed", "8.5", validate_only)`。最后一个参数传 1 只检查，传 0 校验后应用。列表项可按稳定 ID 选择，例如 `items.inventory.definitions[nautilus_berry].unit_weight_g`。值是对应节点的 YAML 文本。
- 错误原因从 `nautilus_tuning_error(ctx)` 读取。未知路径、重复字段、无效引用和不相容的运行状态会拒绝提交。一次提交只更新一个大类。多个关联字段须在同一份候选文档中一起修改。
- [宿主](../src/host/game_host.cpp)在实例完成本轮工作后校验全部受影响场景和未驻留角色，资产与工业变更还检查存档恢复。模块有运行时接口时复用模块校验和应用逻辑。调用参数型模块在下一次计算读取新值。
- [联机服务端](../server/live_rules.hpp)只接收管理员调参。普通数字和布尔值可通过 `config/motion.yaml#movement.sprint_speed` 提交单值，服务端保留原文注释并同步完整的新文档。复杂修改可提交整份文档，单次原始请求上限 96 KiB。失败不增加规则版本。
- 运行时修改不会直接写回源码目录。需要永久改变发行默认值时修改对应 YAML 并重新打包。

## 生效时机

| 时机 | 示例与约束 |
| --- | --- |
| 下一次计算 | 移动速度、AI 感知、交易价格、交互距离、天气。已采集资源沿用当前倒计时，下次采集使用新的周期 |
| 校验后应用 | 背包格数和负重必须容纳已有物品。生产倍率保留已完成工作量。替换动作或武器时如仍有攻击、换装或飞行中的投射物，结束后重新提交 |
| 后续创建 | 初始金币、物资和背包数量仅影响新角色。已有星球保留生成时的半径、地形、静态障碍与出生列表。默认组织权限只影响之后加入的成员 |
| 创建世界或重建会话 | 宇宙生成、初始实例布局、物品和装备结构。在线不允许更换标识或改变装备目录顺序 |

世界存档当前版本为 21。生产任务保存时长、倍率、计时和完成进度，恢复后可以继续调整生产速度。旧存档不自动转换或删除。

## 验收

运行 `cmake --preset dev`、`cmake --build --preset dev` 和 `ctest --preset dev --output-on-failure`。[调参测试](../tests/config_test.cpp)覆盖节点更新、ID 定位、生成参数隔离、非法修改回滚与 Linux 服务端规则发布。真实 WebRTC 需要独立的联机依赖与客户端验收环境。
