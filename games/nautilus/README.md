# Nautilus · 螺屿

螺屿是一款多人星球探索游戏。Godot 桌面端和 Three.js 网页端可以加入同一个世界，一起采集、战斗和建设家园。本目录包含两个客户端共用的 C++ 游戏逻辑和联机服务端。

本页提供启动、源码和测试入口。玩法设想、系统职责和规则约束统一见[设计总览](docs/README.md)。[业务模块](docs/business-modules.md#现有公共边界)通过 C++ 宿主接入。飞船编组、付费购星、行星工程等新增操作尚未开放给客户端。

## 开始游玩

首次从源码运行时，先按[本地依赖说明](../../scripts/local-dependencies.md)准备对应平台的环境。

1. **创建或加入世界**　启动 [Godot 桌面端](../../engines/godot/nautilus/README.md)，输入角色名。普通模式会查找局域网内的世界。没有房主时，具备服务端依赖的电脑可以在本机托管。
2. **邀请网页玩家**　房主在世界菜单点击「复制网页加入码」，将加入码和服务器地址发给队友。队友打开 [Three.js 网页端](../../engines/threejs/nautilus/README.md)，填写角色名、服务器地址和加入码，点击「登录并进入世界」。
3. **与队友会合**　在星图中选择同一颗星球的同一条公共分线。桌面端的建造和设施操作见[星球家园](../../engines/godot/nautilus/README.md#星球家园)。

本机调试使用[开发启动入口](../../scripts/local-dependencies.md#nautilus-本机开发)，只连接本机世界。**调试与普通游玩共用存档。**

## 开发入口

| 任务 | 从这里开始 |
| --- | --- |
| 查找配置或调整参数 | [配置文件目录](config/README.md) · [网页调试与配置工具](../../tools/config-editor/README.md) |
| 修改游戏规则与角色行为 | [规则解析](rules/) · [组件与系统](ecs/) · [通用模块](../../modules/README.md) |
| 排查旅行或存档问题 | [宿主](src/host/) · [场景](src/scene/) · [持久化](src/persistence/) |
| 接入客户端 | [本地 C 接口](include/nautilus/nautilus_api.h) · [联机协议](network/game.fbs) · [服务端](server/) |
| 调整模型与外观 | [表现配置](config/presentation.yaml) · [全局资源与授权](../../assets/README.md) |

## 本地验证

在 Linux 或 WSL 的仓库根目录运行 [Nautilus 原生测试](tests/)。

```sh
cmake --preset dev
cmake --build --preset dev
ctest --preset dev -R '^nautilus[.]'
ctest --preset dev -L '^G1$' -V --no-tests=error
```

[G1 玩法回归](tests/scenarios/)在独立的宿主世界中执行八个玩家场景和一条连续流程。详细结果与复现命令见[开发路线](docs/roadmap.md#g1-操作与验收记录)。当前世界存档版本为 24，旧档不会自动迁移或删除。

[Godot 联机验收](../../engines/godot/nautilus/README.md#真实联机验收)用独立临时世界启动一至三个客户端，可按[玩法](tests/godot_lan_test.py)单独复测。协议、弱网和跨端用例分别见 [WebRTC](tests/lan_test.py)、[弱网代理](tests/weak_link_test.py)和[跨端会合](tests/cross_client_test.py)。[固定步基准](tests/performance_benchmark.cpp)只测模拟开销，多实例调度和网络负载分别见[场景压测](tests/scene_stress.cpp)和[网络压测](tests/rtc_stress.py)。
