# 逐模块开发路线

个人开发采用单模块在制策略：同时最多一个主要逻辑模块处于开发状态。每个阶段完成设计、功能、测试、Demo、基准和文档，再开始下一阶段。不以预估工期代替验收。

| 阶段 | 目标 | 最小可验收版本 | 后续打磨 |
| --- | --- | --- | --- |
| P0 | 仓库初始化 | 目录、设计文档、CMake 配置 | 确定第一模块接口 |
| P1 | Character | 创建/销毁、属性、生命值、状态、模板加载 | 批量状态处理、存储布局 |
| P2 | Inventory | 物品定义、堆叠、容量、增删与转移 | 持久化、边界和事务测试 |
| P3 | Equipment | 穿脱、槽位、属性修正、与背包联动 | 耐久、限制、换装 |
| P4 | Combat | 独立命中、伤害、暴击、有序减伤与批量 C API | 更多规则与引擎适配 |
| P5 | AI | 独立感知、评分、行为选择、方向、阵型、批量决策 | 群体协调、空间索引、避让及复杂战术 |
| P6 | Economy | 钱包、报价、买卖与交易流水 | 生产消费、供需、资源循环 |
| P7 | Assets | 资源索引、授权、模型与动画导入规范 | LOD、压缩、跨引擎导入验证 |

P7 是资源库系统化建设阶段，不阻碍此前使用少量授权明确的占位资源。Three.js 演示可在 P1 或 P4 结束后按实际需求加入，不独立扩建完整渲染框架。

## P1 Character

- [x] 完成角色模块 v0.1 设计基线，确定 ID、属性、生命周期语义和所有权；见 [设计](../modules/character/docs/design.md)。
- [x] 落地最小 C++ 公共接口和核心测试。
- [x] 实现创建、查询、销毁、属性修正、生命值和状态更新；核心测试通过。
- [x] 接入 YAML 解析与配置校验，并添加测试；C++ YAML 测试通过。
- [x] 实现控制台 Demo，不依赖任何引擎；测试通过。
- [x] 完成 100 / 1,000 / 10,000 角色基准及峰值进程内存记录，见 [测试记录](../modules/character/docs/verification.md)。
- [x] 完成统一 C API、Linux CMake/CTest、WASM 与 Three.js 浏览器验证（[CI](https://github.com/wangshushadow-boop/gamekit/actions/runs/46394465705)）。
- [x] 用户已确认本地测试成功；验收基线为提交 `7daa6558a16e8705c08e0f14171f4902ced72d74`。
- [ ] 创建 Git Tag `character-v0.1.0`（GitHub 接口未提供创建标签能力，本地执行 `git tag character-v0.1.0 7daa6558a16e8705c08e0f14171f4902ced72d74 && git push origin character-v0.1.0`）。

## P2 Inventory

- [x] v0.1 设计、YAML、C++、C API、控制台和网页代码。
- [x] CI 原生、WASM、浏览器及基准验证（[CI](https://github.com/wangshushadow-boop/gamekit/actions/runs/46402996810)）。
- [ ] 用户本地验收和版本标签。

## P3 Equipment

- [x] 装备规则、穿戴/卸下/换装、统一 C API、控制台及网页集成。
- [x] 装备原生、WASM、浏览器及基准验证（[CI](https://github.com/wangshushadow-boop/gamekit/actions/runs/46405778071)）。
- [x] 三模块综合 3D Demo 代码与浏览器测试。
- [x] 三模块综合 Demo CI 验证（[CI](https://github.com/wangshushadow-boop/gamekit/actions/runs/46407471949)）。
- [ ] 用户本地验收及版本归档。

## P4 Combat

- [x] 根据最新设计改为无状态计算库，独立 C++ / C API / YAML。
- [x] 四模块综合 Demo 与原生、WASM、浏览器测试代码。
- [x] CI 原生、WASM、浏览器及批量基准验证（[CI](https://github.com/wangshushadow-boop/gamekit/actions/runs/46417571405)）。
- [ ] 本地验收与版本归档。

## P5 AI

- [x] 独立算法、YAML、原生 C API、WASM 与批量接口。
- [x] Nautilus 动物决策接入及测试代码。
- [x] CI 与基准验证（[CI](https://github.com/wangshushadow-boop/gamekit/actions/runs/46566368293)）。
- [ ] 本地验收。

## P6 Economy

- [x] 货币钱包、整数价格、原子买卖、流水及重复请求处理。
- [x] 原生/C API/WASM、Nautilus 商店与 v2 存档接入。
- [x] CI 与基准验证（[CI](https://github.com/wangshushadow-boop/gamekit/actions/runs/46568625168)）。
- [ ] 本地验收。

## Nautilus v0.2 家园玩法

- [x] 家园资源采集、制作、建筑摆放与回收、昼夜、v3 存档与身份边界实现。
- [x] 原生、WASM 验证；原浏览器摆放回归存在超时，v0.3 修正测试站位恢复。
- [ ] 浏览器及人工验收。

## Nautilus v0.3

- [x] 四类可选星球、Seed 地形/水系、随机资源、天气、图鉴、v4 迁移与测试代码。
- [x] v0.3 星球生成 CI 通过；美术版原生 27 项及 WASM 通过，浏览器回归存在超时。
- [ ] 美术浏览器及人工验收。
- [x] 三层目录分离：games 纯业务、adapters/<engine>/<game> 最终产品、modules 通用核心；根 assets 统一模型与授权，游戏按 ID 引用。迁移回归待验收。

## Nautilus v0.4 宇宙与旅行

- [x] 三维有限区块、确定性星球坐标、无主/私人/废弃/公共所有权。
- [x] 原子旅行及搬家、玩家与星球独立持久数据；开发阶段不保留历史存档兼容。
- [x] 独立气候模板、天气/昼夜与基础生态影响、星图及天气表现。
- [x] Draco 本地解码器接入及回归测试代码。
- [x] 删除历史单星球入口、旧天气与旧存档结构，统一当前 Universe 模型及测试。
- [ ] 原生、WASM、浏览器及人工验收。
- [宇宙与场景实现](../games/nautilus/docs/universe-design.md)

## Nautilus 后续玩法

[游戏设计](../games/nautilus/docs/game-design.md)统一记录多人动作、星际探索、星球经营和宇宙事件的目标、通用模块分工及建议验收顺序。当前联机能力与实测范围见[游戏入口](../games/nautilus/README.md)和[场景压测](../games/nautilus/docs/scene-stress.md)。

## 后续集成检查点

P3 验证 Character + Inventory + Equipment；P4 验证角色装备能改变战斗计算；P5 验证玩家与 AI 通过业务层调用同一战斗计算接口；P6 验证交易与物品归属守恒。所有检查点须有可重复的集成测试。

性能目标先作为测量场景，非承诺容量：战斗计算使用 100/1000/10000/100000 行固定批量输入；AI 使用不同实体规模的固定场景。记录批量计算或模拟步 p50/p95/p99、峰值内存、实体数、活跃实体数、硬件和构建参数。发现瓶颈后再设定预算并优化。

## Action v0.1（Nautilus 真实复用需求）

- [x] 独立动作模块：标签准入、生命周期、取消窗口、单槽优先级缓存。
- [x] Nautilus 全身动作组接入及跳跃准入，保持既有输入/运动/伤害接口。
- [x] 模块测试与既有游戏回归测试接入 CTest。
- [ ] 原生、WASM、Godot 及人工验收；独立动画分层和性能测量后续按真实需求推进。
