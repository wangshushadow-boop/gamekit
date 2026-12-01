# Nautilus · 螺屿

单人第三人称小星球游戏。Windows 双击 `scripts/run_nautilus.cmd`（Ubuntu-24.04 WSL）；Linux 在仓库根目录执行：

```bash
./scripts/build.sh all
./scripts/run_web.sh
```

访问 http://localhost:8080/nautilus/ 。既有存档键 nautilus.island.v1 与 JSON v1 数据字段保持兼容。

## 试玩

- W/S 前进后退，A/D 转向；Shift 冲刺、Ctrl 蹲下、空格跳跃、G 防御。
- 鼠标右键拖动环视，滚轮缩放，触屏单指拖动；左键或按钮挥工具。
- E 采浆果/喂兔，R 种植，35 秒后成熟。壳角兽受击蓄力冲撞，玩家可侧身躲避、跳跃或正面防御。动物落败休养，玩家生命耗尽重生，工具 ID 保留。

## 架构

```text
adapters/threejs/     输入、C ABI 编解码、Three.js 表现、localStorage
include/nautilus/     游戏公共 C API 与原生 C++ 接口
src/                 球面运动、游戏规则、固定步长、YAML 加载、存档恢复
templates/           Character / Inventory / Equipment / AI YAML
world.yaml           游戏配置
tests/               无渲染原生测试
```

游戏 C++ 直接链接 Game Kit 五模块，不改变它们的接口。Character 拥有生命与攻击/防御等属性；Inventory 拥有浆果与工具实例；Equipment 提供工具加成；Combat 返回命中和伤害；AI 负责兔子觅食、跟随评分及壳角兽选敌，原有行为状态机由业务保留。球面位置及切向朝向仍由游戏核心持有。引擎只调用 Nautilus C API，不需要分别调用五模块。原生动态库 `nautilus_api`、静态库 `nautilus_core`、浏览器 `nautilus/nautilus.wasm` 共用实现。

时间由引擎传入实际经过毫秒；C++ 内部 20ms 固定步长，最多补算 10 步。浏览器 timer 推进模拟，RAF 只读取最近快照，不执行游戏规则；后台暂停。不引入新线程。存档校验及恢复由 C++ 完成，平台只负责 JSON 编码与存储。旧存档超容量或果丛超过 4096 时拒绝加载且不覆盖原存档。

## 接入其他引擎

见 [接口设计](docs/design.md) 及 [nautilus_api.h](include/nautilus/nautilus_api.h)。原生构建后，数据目录 `build/dev/examples/nautilus/data` 包含 world.yaml、templates/、combat.yaml，传给 nautilus_create；WASM 内嵌同一组 YAML。Unity 可使用 P/Invoke，Unreal 可直接链接 C++ 或 C ABI，Godot 可写 GDExtension。其他引擎未实际验证。

## 验证

```bash
ctest --preset dev -R nautilus
node examples/nautilus/wasm-smoke.cjs build/web/site
node examples/nautilus/browser-smoke.cjs build/web/deps
```

浏览器测试需先启动 8080 端口服务并安装 Playwright/Chromium。原生测试覆盖游戏玩法、固定步、模块联动、死亡重生与存档失败不改变会话；WASM 测试覆盖真实 C ABI。浏览器测试验证启动、镜头普通拖动、缩放、采摘种植、读档及移动；真实 Pointer Lock 仍需人工验证。当前未加入跨引擎专用适配、联网或渲染插值。
