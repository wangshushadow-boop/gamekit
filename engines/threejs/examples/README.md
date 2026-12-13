# Game Kit 模块使用示例

C++ 核心通过 Emscripten 编译成 WASM，真实 YAML 模板内嵌在 WASM 中。Three.js 仅负责占位方块渲染、输入及性能展示，不重写业务逻辑。本目录只演示通用模块及其组合，不依赖具体游戏。Nautilus 业务位于 [games/nautilus](../../../games/nautilus/README.md)，最终网页位于 [engines/threejs/nautilus](../nautilus/)。

## 直接体验（无需编译）

[下载已通过 CI 测试的 gamekit-web](https://github.com/wangshushadow-boop/gamekit/actions/runs/46394465705/artifacts/15365514051)（GitHub 登录后下载，产物有保留期限），解压到独立目录，在包含 index.html 的目录执行：

```bash
python3 -m http.server 8080
```

浏览器打开 http://localhost:8080 。[验证结果](https://github.com/wangshushadow-boop/gamekit/actions/runs/46394465705)：Linux CTest 4/4、WASM 及 Chromium 浏览器三种角色规模测试通过。Pages 尚未部署。

## 本地运行

先按 [本地依赖准备](../../../scripts/local-dependencies.md) 手动准备 Emscripten 4.0.15、yaml-cpp 0.8.0 源码、Three.js 0.170.0、Node.js 与美术资源。仓库根目录运行：

```bash
./scripts/linux/setup.sh --web
./scripts/linux/build.sh web
./scripts/linux/run_web.sh
```

上述脚本及 Web CMake 均不下载依赖；检查失败会给出手动命令。

浏览器打开 http://localhost:8080 。支持 100 / 1000 / 10000 个角色、选中角色、扣血/回血、属性加成及移动。需 WebGL 2。页面不需要外部 CDN。

## 批量接口

JS 分配 BigInt 角色编号，使用 `demo_character_get_snapshots` 一次读取每行 64 字节的数值面板。布局、移动、选中和颜色由示例场景管理。详见[角色接口](../../../modules/progression/character/docs/c-api.md)。

页面显示创建、读取及复制、实例数据更新耗时和 FPS。实例数据更新时间不是 GPU 渲染耗时。30 次基准只测读取及复制。Node smoke 检查三个规模的字段、属性修正、死亡与位姿，不代替浏览器 WebGL 测试。

## GitHub Actions / Pages

工作流会编译原生库、运行 CTest、构建 WASM、运行 Node smoke 和无头 Chromium 页面测试，产物为 gamekit-web。若要公开网页，在 Settings → Pages → Build and deployment → Source 选择 GitHub Actions，然后在 Actions 手动运行 Game Kit build and test 并勾选 deploy_pages。部署成功后地址为 https://wangshushadow-boop.github.io/gamekit/ 。首次配置前该地址不保证可用。

## 背包测试

同一个静态测试站点提供 inventory.html，独立 C++/WASM 背包模块。运行 `./scripts/linux/build.sh web` 与 `./scripts/linux/run_web.sh` 即可验证。页面使用普通 HTML 网格显示物品，不为二维背包额外引入 3D 渲染；角色页面保持原有 Three.js 渲染。

## 装备集成测试

打开 http://localhost:8080/equipment.html 。三个模块在同一 WASM 中共享 Context；添加铁剑、穿戴、换钢剑、卸下、穿铁盔，查看实时属性与背包归属。背包容量为 3 槽，可测试满槽卸下失败和满槽换装成功。二维装备页不引入额外渲染依赖。

## 三模块综合 Demo

运行 `./scripts/linux/build.sh web` 和 `./scripts/linux/run_web.sh` 后访问 http://localhost:8080/demo.html 。同一页面显示 Three.js 几何体步兵、生命/体力/攻击/防御、7 个装备槽及 3 槽背包；初始物品铁剑、钢剑、铁盔各一件。WASD/方向键或按钮分步移动，穿戴/换装/卸下会同步外观与属性。背包可增删、堆叠、拆分、合并；其他容器转移仍在独立背包测试页验证。

复用 equipment.wasm、InventoryClient 和 EquipmentClient；没有额外 WASM 实例或新增核心接口。生命、装备和物品状态来自 C API。场景管理坐标、朝向、输入与显示，移动不包含碰撞或寻路。重置会重新加载本地测试会话，不做持久化。综合浏览器测试：`node engines/threejs/tests/demo-browser-smoke.cjs build/web/deps`（已安装 Playwright/Chromium 且服务器在 8080 运行）。

## 四模块战斗集成

综合 Demo 原路径 /demo.html 增加红色目标（距初始玩家 3 米）。W 前进两次后攻击：空手伤害 7、铁剑 15、钢剑 22；敌人攻击基础防御角色为 7，穿铁盔后为 2。攻击时机、角色存活检查和生命值应用属于业务层。Combat 独立 WASM 不持有任何角色状态；无自动攻击、动画时序或冷却。Node 测试 `node engines/threejs/tests/combat-smoke.cjs build/web/site`；浏览器测试 `node engines/threejs/tests/combat-browser-smoke.cjs build/web/deps`。

## 发布与验证

页面源码按示例名称分组，脚本集中在[浏览器和 WASM 测试目录](../tests/)。

| 示例或功能 | 浏览器地址 | 测试 |
| --- | --- | --- |
| character | / | character-smoke.cjs、character-browser-smoke.cjs |
| inventory | /inventory.html | inventory-smoke.cjs、inventory-browser-smoke.cjs |
| equipment | /equipment.html | equipment-smoke.cjs、equipment-browser-smoke.cjs |
| spatial | 独立 XZ 圆形与扇形筛选 | spatial-smoke.cjs |
| combat | /demo.html 的战斗功能 | combat-smoke.cjs、combat-browser-smoke.cjs |
| ai | 无独立页面 | ai-smoke.cjs |
| economy | 无独立页面 | economy-smoke.cjs |
| integrated | /demo.html | demo-browser-smoke.cjs |

网页发布到原 site 根目录；通用 JS Client 由 engines/threejs/common/bindings 提供。原生控制台 demo 仍在 modules/<category>/<module>/demo/，不重复迁移。
