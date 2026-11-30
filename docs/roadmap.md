# 逐模块开发路线

个人开发采用单模块在制策略：同时最多一个主要逻辑模块处于开发状态。每个阶段完成设计、功能、测试、Demo、基准和文档，再开始下一阶段。不以预估工期代替验收。

| 阶段 | 目标 | 最小可验收版本 | 后续打磨 |
| --- | --- | --- | --- |
| P0 | 仓库初始化 | 目录、设计文档、CMake 配置 | 确定第一模块接口 |
| P1 | Character | 创建/销毁、属性、生命值、状态、模板加载 | 批量状态处理、存储布局 |
| P2 | Inventory | 物品定义、堆叠、容量、增删与转移 | 持久化、边界和事务测试 |
| P3 | Equipment | 穿脱、槽位、属性修正、与背包联动 | 耐久、限制、换装 |
| P4 | Combat | 1v1 至多人、固定步进、攻击与伤害 | 近战/远程、格挡、效果、规模压测 |
| P5 | AI | 感知、选敌、追击、攻击意图 | 寻路/避让、群体行为、分频及并行 |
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

## 当前任务：P3 Equipment

- [x] 装备规则、穿戴/卸下/换装、统一 C API、控制台及网页集成。
- [x] 装备原生、WASM、浏览器及基准验证（[CI](https://github.com/wangshushadow-boop/gamekit/actions/runs/46405778071)）。
- [x] 三模块综合 3D Demo 代码与浏览器测试。
- [ ] 综合 Demo CI 验证及人工体验。
- [ ] 用户本地验收后进入 P4 Combat。

## 后续集成检查点

P3 验证 Character + Inventory + Equipment；P4 验证角色装备能改变战斗计算；P5 验证玩家与 AI 使用同一指令路径；P6 验证交易与物品归属守恒。所有检查点须有可重复的集成测试。

性能目标先作为测量场景，非承诺容量：战斗与 AI 使用 1v1、10v10、100v100、1000v1000 的固定输入场景。记录每模拟步 p50/p95/p99、峰值内存、实体数、活跃实体数、硬件和构建参数。发现瓶颈后再设定预算并优化。
