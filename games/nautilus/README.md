# Nautilus · 螺屿

Nautilus 在同一个宇宙中运行多个场景。Godot 桌面玩家和 Three.js 网页玩家可以加入同一个 C++ 权威宿主，独立旅行、在地表会合、采集、战斗和经营家园。

**[游戏设计与模块分工](docs/game-design.md)** 记录长期目标。当前版本可通过星图进入地表、太空、室内和副本。后三类场景支持基础移动和角色交接，完整战斗、驾驶飞船、付费购星和行星工程仍属规划。

## 文档导航

| 想了解的内容 | 入口 |
| --- | --- |
| 核心需求、扩展玩法、通用模块与业务层边界 | [游戏设计](docs/game-design.md) |
| 启动、加入码、键位、联机协议与跨端验收 | [局域网合作](docs/lan.md) |
| C ABI、业务层 ECS、动作、装备、AI 与调参 | [业务实现](docs/design.md) |
| 实例与分线、角色迁移、所有权、生产和存档 | [宇宙与场景](docs/universe-design.md) |
| 模型、动画、资源引用和美术验收 | [美术接入](docs/art-direction.md) |
| 物理依赖、双人平台和地表预测测试 | [Jolt 接入](docs/jolt-platform.md) |
| 场景调度、WebRTC 压测命令与实测记录 | [场景压测](docs/scene-stress.md) |

## 开始游玩

- [Godot 桌面端](../../adapters/godot/nautilus/README.md)默认发现并加入已有世界。具备服务端依赖时也能在本机托管。
- [Three.js 网页端](../../adapters/threejs/nautilus/README.md)在构建并启动本地站点后访问 [Nautilus](http://localhost:8080/nautilus/)，填写房主地址与网页加入码。两个客户端都需要联机宿主。
- 在星图上选择星球可自动分线，选择指定的公共分线可与队友会合。角色携带装备、背包和钱包旅行，建筑、植物和当地商店留在原地表实例。

## 星球家园

默认按 H 打开家园。靠近营地制作套件，选择空地、旋转预览并确认放置。靠近设施后按权限存取物品或安排生产。[家园目录](templates/home/catalog.yaml)定义长椅、小屋和以下设施的建造配方与升级参数。

| 设施 | 初始能力 |
| --- | --- |
| 仓库 | 24 个格子，重量上限 100 千克 |
| 灵田 | 1 颗种子，30 秒后收获 2 株灵草 |
| 丹炉 | 2 株灵草，20 秒后得到 1 颗回血丹 |

星球归属与设施权限分别判定。共享建筑按组织授权，私人建筑可单独授权。生产任务按现实时间到期，返回后可领取。背包满时产物保留在设施内。拆除前先取空库存并结清任务。

## 代码与配置

- [组件、场景与业务系统](ecs/)使用[通用模块](../../modules/README.md)。[游戏规则](rules/)加载 [world.yaml](world.yaml) 和 [templates/](templates/) 中的配置。
- [src/](src/) 协调场景、存档和[公开接口](include/nautilus/nautilus_api.h)。[server/](server/) 托管联机世界，[network/](network/) 定义协议。
- [原始资源与授权](../../assets/README.md)集中在根目录。游戏通过[表现配置](templates/presentation.yaml)引用全局资源 ID。
- 联机存档由服务端持有。当前开发版严格校验格式，旧存档不自动迁移或删除。

## 本地验证

在仓库根目录使用[已准备的依赖](../../docs/local-dependencies.md)运行原生测试。仅检查同星球合作时可将最后一条命令的筛选条件改为 `nautilus.local_players`。

```sh
cmake --preset dev
cmake --build --preset dev
ctest --preset dev -R nautilus
```

网页已构建、本地站点已启动且 Playwright 和 Chromium 已就绪时，可运行 `node adapters/threejs/nautilus/browser-smoke.cjs build/web/deps`。完整联机验证另需服务端、姿态数据和客户端，步骤见[联机验收](docs/lan.md#验收)。

原生固定步基准分别覆盖常规 NPC（10、50、100、500）、密集场景（100、500、1,000、2,000）和武装 NPC（10、50、100）。结果只覆盖模拟开销，客户端渲染和网络吞吐需单独测量。

```sh
cmake --preset release
cmake --build --preset release --target nautilus_performance_benchmark -j2
D=build/release/games/nautilus
"$D/nautilus_performance_benchmark" "$D/data"
"$D/nautilus_performance_benchmark" "$D/data" --stress
"$D/nautilus_performance_benchmark" "$D/data" --combatants
```
