# Nautilus · 螺屿 v0.4

单人第三人称小星球游戏。Windows 双击 `scripts/run_nautilus.cmd`（Ubuntu-24.04 WSL）；Linux 在仓库根目录执行：

```bash
./scripts/setup.sh --all
./scripts/build.sh all
./scripts/run_web.sh
```

访问 http://localhost:8080/nautilus/ 。既有存档键 nautilus.island.v1 保持不变；读入 v1 时初始化经济与家园状态，读入 v2 保留经济状态并初始化家园；v3 保留旧版平坦星球，随后统一写入 v4。

## 试玩

- W/S 前进后退，A/D 转向；Shift 冲刺、Ctrl 蹲下、空格跳跃、G 防御。
- 鼠标右键拖动环视，滚轮缩放，触屏单指拖动；左键或按钮挥工具。
- E 采浆果/喂兔，R 种植，35 秒后成熟。壳角兽受击蓄力冲撞，玩家可侧身躲避、跳跃或正面防御。动物落败休养，玩家生命耗尽重生，工具 ID 保留。

## 架构

```text
include/nautilus/     游戏公共 C API 与原生 C++ 接口
src/                 球面运动、游戏规则、固定步长、YAML 加载、存档恢复
templates/           业务 YAML 与 presentation.yaml 资源引用
world.yaml           游戏配置
tests/               无渲染原生测试
```

本目录只含引擎无关业务。最终网页游戏及其 WASM 构建、UI、输入、渲染、平台存档与引擎测试位于 [adapters/threejs/nautilus](../../adapters/threejs/nautilus/)。根 CMake 负责装配。

游戏 C++ 直接链接 Game Kit 六模块，不改变它们的接口。Character 拥有生命与攻击/防御等属性；Inventory 拥有浆果与工具实例；Equipment 提供工具加成；Combat 返回命中和伤害；AI 负责兔子觅食、跟随评分及壳角兽选敌，原有行为状态机由业务保留。球面位置及切向朝向仍由游戏核心持有。引擎只调用 Nautilus C API，不需要分别调用六模块。原生动态库 `nautilus_api`、静态库 `nautilus_core`、浏览器 `nautilus/nautilus.wasm` 共用实现。

时间由引擎传入实际经过毫秒；C++ 内部 20ms 固定步长，最多补算 10 步。浏览器 timer 推进模拟，RAF 只读取最近快照，不执行游戏规则；后台暂停。不引入新线程。存档校验及恢复由 C++ 完成，平台只负责 JSON 编码与存储。旧存档超容量或果丛超过 4096 时拒绝加载且不覆盖原存档。

## 接入其他引擎

见 [接口设计](docs/design.md) 及 [nautilus_api.h](include/nautilus/nautilus_api.h)。原生构建后，数据目录 `build/dev/games/nautilus/data` 包含 world.yaml、templates/、combat.yaml，传给 nautilus_create；WASM 内嵌同一组 YAML。Unity 可使用 P/Invoke，Unreal 可直接链接 C++ 或 C ABI，Godot 可写 GDExtension。其他引擎未实际验证。

## 验证

```bash
ctest --preset dev -R nautilus
node adapters/threejs/nautilus/wasm-smoke.cjs build/web/site
node adapters/threejs/nautilus/browser-smoke.cjs build/web/deps
```

浏览器测试需先启动 8080 端口服务并安装 Playwright/Chromium。原生测试覆盖游戏玩法、固定步、模块联动、死亡重生与存档失败不改变会话；WASM 测试覆盖真实 C ABI。浏览器测试验证启动、镜头普通拖动、缩放、采摘种植、读档及移动；真实 Pointer Lock 仍需人工验证。当前未加入跨引擎专用适配、联网或渲染插值。

## 家园商店

出生点即可交易（靠近家园 4.5 米以内）。默认玩家 20 金币、商人 1000 金币、浆果库存 20、种子库存 30、钢制工具库存 1。浆果买 5 卖 3，种子买 2，钢制工具买 15；点击购买后单独穿戴，攻击从 5 提高到 9。种植优先消耗种子，否则消耗浆果。商店余额和物品有限；价格由 templates/economy/shop.yaml 配置，初始库存、余额由 world.yaml 配置。交易由 Economy + Inventory 原子提交。旧基础工具仍保留，重生保持当前装备。v2 保存双方金币、浆果与种子库存、工具购买/穿戴状态；流水为会话记录，不跨重启。旧 v1 API 保留，不包含经济状态。

## 家园工作台（v0.2）

出生点附近有可重复采集的木材、石料资源点，资源恢复 20 秒。靠近家园制作长椅（1 木材）或小屋（2 木材 + 1 石料），成品进入 Inventory。面朝空地点击摆放，在前方 2.5 米建造，不能与已有建筑、资源点、原住宅及果丛重叠。靠近建筑可收回背包。建筑上限 128，资源与建造状态均由 C++ 管理。制作采用保守容量检查：背包需先能容纳成品，不会在失败时消耗原料。

游戏时间由固定模拟步推进，默认 180 秒一昼夜；关页不推进。v3 存档保存时间、建筑 ID、资源恢复时间与原料/成品数量。宿主可通过 nautilus_create_world 分配独立 player_id / planet_id，旧入口默认 1/1；身份不匹配的 v3 存档拒绝恢复。当前仍是单星球单人版，不含联机、星图、旅行、室内或动态星球生成。其他引擎可直接使用相同 C API。

## 星球生成与生态（v0.3）

首次进入选择森林、海洋、沙漠或冰雪风格，并输入或随机生成 32 位 Seed。相同风格、Seed、生成器版本及配置产生相同地形和初始资源。选择只决定生态参数，实际山地、水域、曲折河道及资源位置仍随机。出生区保留安全平地与近处木材、石料；每颗新星球有 16 个可采集点，木石比例按风格变化。水面是简化的地形网格水域，玩家涉水减速，禁止在水域种植和建造；没有水流、游泳、真实河流侵蚀或完整地形物理。

C++ 生成 129×65 个球面地形样本；Three.js 用顶点高度、分类与配色生成地表，静态装饰不参与业务碰撞。天气按 Seed 和模拟时间变化（晴/雨/风沙/雪），降雨加速浆果成熟，夜晚闲置动物回巢。图鉴记录浆果、木材、石料、兔、兽、水系、山脉。原有动物种类保留，尚未实现新物种繁殖、独立居民职业、钓鱼、季节等。

旧 v1–v3 存档继续使用旧版平坦星球，避免随机生成破坏现有建筑。可点击“新建星球”重新选择风格，旧活动存档保留为 localStorage 的一份 nautilus.island.backup 备份（新建下一次会替换该备份）。v4 保存风格、Seed、生成器版本、图鉴、天气进度与全部资源恢复状态。生成配置在 v1 期间应保持兼容；变更生成规则须升级生成器并设计迁移。当前仍单人本地版，v0.4 新增星图场景切换，不含联机或真实飞船操纵。

## v0.3 美术版（方案 B）
Web 构建按 [presentation.yaml](templates/presentation.yaml) 引用统一资源库，校验并复制本地 19 个 CC0 GLB 模型，详见 [统一资源目录](../../assets/README.md)。地形、坐标、玩法与存档保持原样；真实模型仅替换表现，树木岩石与植被按星球风格变化。角色、兔和兽用骨骼动画，家园的木屋、长椅、桌椅使用实际 GLB，远景星球、飞船与海洋鱼是装饰，尚非星际旅行或钓鱼系统。未加入的资源记录于清单，不要求购买付费包。浏览器加载失败显示模型计数和占位降级；缺失资源时脚本打印手动下载命令并退出，不自动联网。

## 宇宙、搬家与独立天气（v0.4）

首次选择家园风格及 Seed，宇宙生成默认 27 个三维区块和无主星球目录；每区块 4–8 个随机星球，另有原点家园。点击「宇宙星图」，选择星球查看 XYZ、风格、天气及归属，可访问无主、废弃或公共星球。认领/搬家会保留玩家金币、背包、装备与图鉴，放弃旧家园并保留其建筑和种植；也可只放弃家园而继续旅行。访客不能种植、建造或拆除。每颗星球共享全局模拟 tick，但独立气候与昼夜。数据见 templates/universe.yaml 和 templates/climate/；新存档 nautilus.universe.v1，旧单星球存档保留且首次导入。详细契约见 [宇宙设计](docs/universe-design.md)。当前有限单人宇宙，不含联网、账号、真实飞行或完整离线生态模拟。
