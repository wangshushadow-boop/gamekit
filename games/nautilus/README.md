# Nautilus · 螺屿 v0.4

引擎无关的星球家园游戏业务。最终 Three.js 产品位于 [adapters/threejs/nautilus](../../adapters/threejs/nautilus/)，美术统一位于根 [assets](../../assets/)。

## 运行

仓库根目录执行：

```bash
./scripts/build.sh all
./scripts/run_web.sh
```

访问 http://localhost:8080/nautilus/ 。首次选择森林、海洋、沙漠或冰雪家园及 Seed，点击宇宙星图可访问、认领、搬家或放弃星球。各星球具有固定坐标、独立天气、昼夜和生态。玩家资产随玩家迁移，建筑、植物和当地商店留在星球。

## 代码结构与配置

- include/nautilus/、src/：Universe、Game、天气、地形、生态、家园、玩家与星球数据持久化；七个通用模块提供角色、物品、装备、战斗、AI、经济。
- templates/universe.yaml：区块、Seed、坐标最小间距、星球权重、所有权策略。
- templates/planet/、templates/climate/：四种星球地形与气候；每颗星球全部使用统一程序化生成及天气系统。
- templates/presentation.yaml：全局美术资源 ID 引用。
- tests/：原生业务、星球生成、Universe 和当前 C ABI 测试。

## 存档与开发规则

当前仅有 Universe 会话入口及 PlayerData / PlanetProgress 的分离存档。浏览器使用 nautilus.world 键，存档格式需与当前配置及 schema_version 完全一致。开发阶段不进行历史版本迁移；不匹配时重新开始。旧存档不自动导入或删除。

C++ 核心通过 [nautilus_api.h](include/nautilus/nautilus_api.h) 暴露游戏级接口；游戏适配不直接修改业务状态。原生数据位于 build/dev/games/nautilus/data，WASM 内嵌相同模板。当前仅实现单机有限宇宙、场景切换旅行，无多人服务端或真实飞船操纵。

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
