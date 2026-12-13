# Game Kit 与 Nautilus 开发路线

**下一项是 G2 黑洞主城。** P1–P10 已通过[单模块验收](module-verification.md#2026-12-13-p1p10-通用模块验收)。[G1 双人往返](../games/nautilus/tests/travel_roundtrip_test.cpp)已接通地表动作、旅行、重连和重启恢复。

按下表从上到下执行。同一时间只推进一个主要任务，同组内也逐个完成。每项验收后勾选，在该项旁附上实现提交或验证记录，再更新文首的下一项。未通过时记录失败原因和剩余工作。

| 顺序 | 阶段 | 交付物 |
| --- | --- | --- |
| 1 | [通用模块开发](#通用模块开发) P1–P10 | 已完成 20 项，新增 18 个模块，临时队伍和成就复用已有模块 |
| 2 | [Nautilus 业务集成](#nautilus-业务集成) G1–G10 | 在权威世界中逐项完成玩法，验证联机、存档与客户端体验 |

[游戏设计](../games/nautilus/docs/README.md#设计范围)定义需求与玩法，本页维护执行顺序。已有实现以[模块目录](../modules/README.md)、[模块验证记录](module-verification.md)和 [Nautilus 业务文档](../games/nautilus/README.md)为准。下方复选框跟踪各项验收结果。

## 通用模块开发

本轮以原有 33 个模块为基础，优先复用已有能力。每项开始时按[模块设计原则](../modules/README.md)确认使用场景、状态归属和独立复用价值。已有能力足够时，记录复用方式和测试依据后勾选该项。需要独立实现时，在 `modules/` 内开发，模块之间不直接访问彼此的状态，具体游戏规则留给宿主。

### 单模块完成标准

1. 明确最小职责、状态不变量、公开接口、错误处理和依赖，先写正常、边界和失败用例。
2. 实现引擎无关的 C++20 代码，提供可运行的独立 Demo。需要配置时使用带中文字段注释的 UTF-8 YAML。
3. 按[独立接入说明](../tests/standalone/README.md)在空白工程验证构建、测试、Demo 和基准。记录命令、环境、输入规模和真实结果。
4. 更新模块 README、设计文档和已知限制，对照[完成验收清单](definition-of-done.md)检查。跨模块测试随实际玩法在 G 阶段执行。

### P1 载具

- [x] **[Vehicle](../modules/motion/vehicle/README.md)**（`vehicle`）管理上下车、换座与驾驶资格。两人争同一座位只能一人成功，换座失败保留原座位。实体控制权仍由 Actor 管理。（`2e996df`）

### P2 地形

- [x] **[Terrain](../modules/world/terrain/README.md)**（`terrain`）支持地形采样、局部挖掘和填充。验证修改范围、边界查询与恢复后采样一致。（`2e996df`）

### P3 建筑

- [x] **[Construction](../modules/industry/construction/README.md)**（`construction`）管理构件连接、吸附和支撑关系。无效连接不改变原结构，占地检查复用 Placement。（`f00359d`）
- [x] **[Destruction](../modules/industry/destruction/README.md)**（`destruction`）计算结构损坏与失效范围。重复处理已失效的构件不会再次触发移除。（`f00359d`）

### P4 工业

- [x] **[Energy](../modules/industry/energy/README.md)**（`energy`）计算供需、储能和分配。供电不足时分配总量不超过可用量。（`f00359d`）
- [x] **[Logistics](../modules/industry/logistics/README.md)**（`logistics`）安排运力、配送和取消。验证容量限制、任务释放与重复到达。实际物品转移交给宿主。（`f00359d`）

### P5 多人活动

- [x] **[Party](../modules/community/organization/README.md)**（复用 `organization`）用独立的 OrganizationManager 实例处理临时邀请、入队、离队和队长交接，队伍变化不影响公会身份。（`54c8d96`）
- [x] **[WorldEvent](../modules/activities/world_event/README.md)**（`world_event`）按宿主时钟推进触发、阶段和结束。重复推进到相同时刻不会重复结束。（`54c8d96`）
- [x] **[Instance](../modules/activities/instance/README.md)**（`instance`）校验挑战准入，隔离队伍进度，重置后拒绝旧代次请求。场景装配、调度和旅行由 Nautilus 负责。（`54c8d96`）

### P6 商业

- [x] **[Market](../modules/trade/market/README.md)**（`market`）处理挂单、求购、撮合与撤单。部分成交后只允许撤销剩余数量，货币结算复用 Economy。（`717d07c`）
- [x] **[Contract](../modules/trade/contract/README.md)**（`contract`）记录委托、交付、履约与违约。验证到期边界和重复交付。（`717d07c`）

### P7 生存环境

- [x] **[Environment](../modules/world/environment/README.md)**（`environment`）根据暴露时长和环境条件计算影响。验证阈值、零时长和条件切换。（`8f4271c`）
- [x] **[Needs](../modules/progression/needs/README.md)**（`needs`）推进饥饿、休息等需求。消耗和恢复均遵守上下限。（`8f4271c`）

### P8 科技成长

- [x] **[Research](../modules/progression/research/README.md)**（`research`）检查科技前置条件，推进研究并解锁。拒绝循环依赖和重复解锁。（`a892761`）
- [x] **[Profession](../modules/progression/profession/README.md)**（`profession`）管理职业与熟练度。验证多个职业独立成长和等级阈值。（`a892761`）

### P9 文明社会

- [x] **[Population](../modules/world/population/README.md)**（`population`）统计迁入、迁出和就业。岗位分配不超过可用人口与岗位数。（`a5ced02`）
- [x] **[Dialogue](../modules/behavior/dialogue/README.md)**（`dialogue`）根据条件选择对话分支，验证无可用选项与正常结束。具体台词和任务后果由游戏定义。（`a5ced02`）

### P10 社交

- [x] **[Social](../modules/community/social/README.md)**（`social`）管理好友申请、关系和屏蔽。验证重复申请和解除关系。（`2a28c9c`）
- [x] **[Mail](../modules/community/mail/README.md)**（`mail`）管理离线投递和领取状态。附件交付失败后可重试，成功后不能重复领取。（`2a28c9c`）
- [x] **[Achievement](../modules/activities/objective/README.md)**（复用 `objective`）用计数和发现目标记录成就，重复达成或恢复进度后不会再次报告首次完成。（`2a28c9c`）

## Nautilus 业务集成

在 `games/nautilus/` 定义玩法、场景、权限与持久化，客户端输入、画面和界面由 `engines/<engine>/nautilus/` 实现。按下列顺序接入已经验证的能力。R 编号沿用最初十项需求的顺序，业务边界见[模块与接口](../games/nautilus/docs/business-modules.md)。每项用公开接口验证成功和失败路径，确认跨模块状态一致。

- [x] **G1 多人动作与场景运行**（R01、R02）。从现有联机、地表战斗与场景交接开始。两名玩家会合、战斗、分开旅行并重连，失败时保留原驻留关系和资产。见[身份、驻留与旅行](../games/nautilus/docs/README.md#身份驻留与旅行)。
- [ ] **G2 黑洞主城**（R03）。开放市场、任务大厅、赌场和室内服务。验证 NPC 对话、日常与副本任务接取、好友会合和交易回执。商店交付失败时余额不变。
- [ ] **G3 飞船与航行**（R02）。从室内登船，分工驾驶，离开地表、穿越太空、停靠空间站并再次着陆。验证上下船、换驾和实际移动，交接失败时原驾驶员仍可控制飞船。
- [ ] **G4 探索与副本**（R04）。在无主星球采集、探索、组队挑战，返回主城交付任务。核对收益、发现记录和成就。两支队伍的副本进度互不影响，退出重入不重复发奖。
- [ ] **G5 购星与自由建设**（R05）。验证同星竞购只成交一次，挖水库、堆山、拼建住宅和厂房，重进后地形、设施与产权一致。占地冲突不扣料，重复拆除不重复回收。
- [ ] **G6 工业与贸易**（R03、R04、R05）。接通电厂、生产线和运输航线，完成玩家订单与离线交付，核对库存、钱包和邮件回执。缺电、满仓或取消时物料守恒，交付失败不扣款，重试不重复发货。
- [ ] **G7 星球保护与攻防**（R05、R06、R07、R08）。验证安全声明双向限制、延时出警、警力配置、悬赏、无主星球争夺、太空遭遇与地表攻防。据点归属唯一，成员变动及时生效，私人仓库授权独立。
- [ ] **G8 公会、外交与文明**（R05 及扩展）。验证共同建设、联盟关系、居民就业、环境需求、职业与科技进度，离线产出只结算一次。核对缺工和缺料时的产量与收支。
- [ ] **G9 宇宙 Boss 与动态事件**（R10）。多队参与同一随机事件，验证阶段推进、支援贡献、重连去重和奖励结算。超时和重复结束只产生一次结算。单独测量同场负载。
- [ ] **G10 行星工程**（R09、R06）。建造行星发动机，移动星球并返回家园。核对保护限制、合并后的唯一归属，以及失败时两星资产不变。

### 集成验收

每项补充可重复的业务测试。按改动范围从仓库根目录运行 `cmake --preset dev`、`cmake --build --preset dev` 和 `ctest --preset dev`。涉及网络或表现时，按[联机用例](../games/nautilus/tests/lan_test.py)和[跨端用例](../games/nautilus/tests/cross_client_test.py)补充真实客户端验证。涉及同场人数和调度时，按[场景压测](../games/nautilus/tests/scene_stress.cpp)记录环境及结果。

整体验收时，两名玩家从主城组队出发，登船探索、挑战副本、带回材料、交易购星、建厂履约，再重启宿主复查角色、星球和资产。另行复测安全声明、公共争夺、宇宙事件与行星合并的失败路径。记录实际通过项、未完成项和 CI 状态。
