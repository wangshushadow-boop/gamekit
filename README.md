# Game Kit

面向个人开发者的、引擎无关的 C++ 游戏模块库。以逐个模块完成、独立测试、稳定接口和可重复性能测试为目标，而不是重新实现一个游戏引擎。

## 范围与当前状态

当前有 51 个独立 C++ 模块和 2 个跨模块事务库。Nautilus 负责组合通用能力，并保留具体玩法。[模块目录](modules/README.md)介绍每个模块的用途和示例，接入方法见[独立工程](tests/standalone/README.md)。

| 模块 | 职责 | 状态 |
| --- | --- | --- |
| [Spatial](modules/motion/spatial/README.md) | 稀疏三维网格、球面与直角坐标范围查询 | 已接入 Nautilus |
| [Simulation](modules/runtime/simulation/README.md) | 固定步长、错峰调度、执行预算与任务队列 | 已接入 Nautilus |
| [Actor](modules/runtime/actor/README.md) | 运行实体注册、身份查找与控制权切换 | 已接入 Nautilus |
| [Movement](modules/motion/movement/README.md) | 重力积分、曲线采样、冲量分步与位移限幅 | 已接入 Nautilus |
| [角色](modules/progression/character/README.md) | 命名属性、成长与资源 | 可独立构建与恢复 |
| [背包](modules/items/inventory/README.md) | 多容器、堆叠与批量事务 | 可独立构建与恢复 |
| [装备](modules/items/equipment/README.md) | 可配置槽位与属性修正描述 | 可独立构建与恢复 |
| [动作](modules/battle/action/README.md) | 多组互斥、标签、取消窗口、优先级缓存 | 可独立构建与恢复 |
| [能力](modules/battle/ability/README.md) | 多来源授予、激活条件、消耗计划、冷却与充能 | 已接入 Nautilus |
| [状态效果](modules/battle/status_effect/README.md) | 持续时间、来源、叠加、周期事件与标签 | 已接入 Nautilus |
| [战斗](modules/battle/combat/README.md) | 命中、倍率、暴击与有序减伤 | 无状态，可独立构建 |
| [AI](modules/behavior/ai/README.md) | 感知、选敌、评分、方向、阵型、批量决策 | 无状态，可独立构建 |
| [经济](modules/trade/economy/README.md) | 货币、报价、结算与流水 | 可独立构建与恢复 |
| [访问控制](modules/community/access_control/README.md) | 资源归属、访问范围、授权、权限查询与版本校验 | 已接入 Nautilus |
| [Organization](modules/community/organization/README.md) | 组织创建、成员邀请、角色变更和领导权转移 | 已接入 Nautilus |
| [Faction](modules/community/faction/README.md) | 有向关系、双向规则和默认态度查询 | 已接入 Nautilus |
| [Spawn](modules/runtime/spawn/README.md) | 候选点筛选、加权选择、容量和刷新冷却 | 已接入 Nautilus |
| [Significance](modules/runtime/significance/README.md) | 多观察者距离、分级滞回和更新频率建议 | 已接入 Nautilus |
| [Weather](modules/world/weather/README.md) | 按气候、种子和绝对模拟步查询天气与昼夜变化 | 已接入 Nautilus |
| [Growth](modules/world/growth/README.md) | 分阶段生长、分段倍率、成熟判定和采后再生 | 已接入 Nautilus |
| [Placement](modules/industry/placement/README.md) | 地形许可、圆形与旋转矩形占地和最小净距 | 已接入 Nautilus |
| [Interaction](modules/behavior/interaction/README.md) | 指定或自动选择目标，检查触及距离、朝向、可用性和优先级 | 已接入 Nautilus |
| [Interest](modules/runtime/interest/README.md) | 按观察者维护订阅，计算进入、离开与预算内的更新列表 | 已接入 Nautilus |
| [PerceptionMemory](modules/behavior/perception_memory/README.md) | 记录最后观测、丢失时刻、共享线索和超时遗忘 | 已接入 Nautilus |
| [Objective](modules/activities/objective/README.md) | 管理累计数量和去重发现，判断是否首次完成 | 已接入 Nautilus |
| [Loot](modules/items/loot/README.md) | 根据宿主提供的随机样本、概率和权重计算产出清单 | 已接入 Nautilus 探索任务 |
| [Territory](modules/community/territory/README.md) | 管理归属、认领、转让、释放和争夺进度 | 已接入 Nautilus |
| [Quest](modules/activities/quest/README.md) | 管理任务接取、放弃、完成与重复限制 | 已提供独立与组合示例 |
| [Reservation](modules/runtime/reservation/README.md) | 管理限量资源的预约、到期和释放 | 已提供独立与组合示例 |
| [Reputation](modules/community/reputation/README.md) | 按上下限调整数值并根据阈值计算等级 | 已接入 Nautilus |
| [生产制作](modules/industry/production/README.md) | 批量配方计算、生产队列、取消与领取 | 已接入 Nautilus |
| [物理](modules/motion/physics/README.md) | 可替换碰撞世界、角色移动与刚体模拟 | 支持同一世界回滚，默认 Jolt |
| [寻路](modules/motion/navigation/README.md) | 地面网格烘焙、可达性查询与路径拐点 | 接口已验证，RecastNavigation 后端待验证 |
| [Vehicle 载具](modules/motion/vehicle/README.md) | 座位占用、换座、驾驶资格交接 | 可独立构建，待业务集成 |
| [Terrain 局部地形](modules/world/terrain/README.md) | 高度网格、双线性采样、矩形挖填 | 可独立构建，待业务集成 |
| [Construction 构件连接](modules/industry/construction/README.md) | 指定插槽吸附、单父支撑与拆卸 | 可独立构建，待业务集成 |
| [Destruction 结构损坏](modules/industry/destruction/README.md) | 局部构件耐久、批量损坏与失效清单 | 可独立构建，待业务集成 |
| [Energy 能源分配](modules/industry/energy/README.md) | 单步发电、供电、充放电和弃电 | 可独立构建，待业务集成 |
| [Logistics 物流](modules/industry/logistics/README.md) | 运力占用、在途配送、到达与取消 | 可独立构建，待业务集成 |
| [WorldEvent 世界事件](modules/activities/world_event/README.md) | 按绝对刻度触发、切换阶段和结束 | 可独立构建，待业务集成 |
| [Instance 副本挑战](modules/activities/instance/README.md) | 队伍准入、关卡进度与代次重置 | 可独立构建，待业务集成 |
| [Market 市场](modules/trade/market/README.md) | 买卖挂单、价格与时间优先撮合、撤单 | 可独立构建，待业务集成 |
| [Contract 委托](modules/trade/contract/README.md) | 交付回执、履约与到期违约 | 可独立构建，待业务集成 |
| [Environment 环境暴露](modules/world/environment/README.md) | 按时段累计低于和高于安全区间的暴露量 | 可独立构建，待业务集成 |
| [Needs 需求](modules/progression/needs/README.md) | 按速率和时间推进有界需求值 | 可独立构建，待业务集成 |
| [Research 科技研究](modules/progression/research/README.md) | 前置依赖、研究进度与解锁 | 可独立构建，待业务集成 |
| [Profession 职业](modules/progression/profession/README.md) | 多职业学习、熟练度和等级 | 可独立构建，待业务集成 |
| [Population 人口](modules/world/population/README.md) | 迁入迁出、岗位容量和就业 | 可独立构建，待业务集成 |
| [Dialogue 对话](modules/behavior/dialogue/README.md) | 对话分支、可选项与结束判定 | 可独立构建，待业务集成 |
| [Social 社交](modules/community/social/README.md) | 好友申请、解除关系与屏蔽 | 可独立构建，待业务集成 |
| [Mail 邮件](modules/community/mail/README.md) | 投递、附件领取与重试 | 可独立构建，待业务集成 |
| [美术资源](assets/README.md) | 统一资源库与全局 ID | 19 个 CC0 模型已登记 |

## 工程目录

```text
gamekit/
├── assets/           # 全局资源目录、模型与授权
├── common/           # 共享向量、数学工具和输入约定
├── modules/          # 按用途分类的独立 C++ 模块
│   └── integration/  # 可复用的换装和交易事务
├── games/            # 引擎无关游戏业务
│   └── nautilus/
│       ├── ecs/
│       │   ├── components/  # 角色组件
│       │   ├── systems/     # 业务系统
│       │   └── world/       # 场景、实体与预测
│       ├── rules/           # 玩法规则和配置解析
│       ├── templates/       # YAML 配置
│       ├── include/         # 按相同职责组织的头文件
│       ├── src/             # 会话、场景调度、存档和接口
│       ├── server/          # 权威服务端
│       └── tests/           # 业务测试和基准
├── engines/          # 与 games 同级的引擎实现
│   ├── godot/        # common、nautilus
│   └── threejs/      # common、nautilus、examples、tests
├── tests/            # 仓库级验证，见 tests/README.md
│   ├── standalone/   # 单模块空白工程
│   ├── integration/  # 换装、交易与任务奖励
│   └── stress/       # 跨模块基准和资产守恒压测
├── cmake/            # 本地工具链及依赖配置
├── scripts/          # Windows、Linux 入口分目录，跨平台 Python 工具置于此处
│   ├── windows/      # Windows 客户端与 WSL 联动
│   └── linux/        # Linux / WSL 构建、服务端和 Web 工具
├── .github/workflows/ # CI 自动化
├── docs/             # 总体架构与项目演进原则
├── CMakeLists.txt
├── CMakePresets.json
├── AGENTS.md
└── README.md
```

## 技术基线

C++20（后续通过各目标工具链验证后考虑 C++23）、CMake 3.20+、UTF-8 YAML 游戏配置（字段须有中文注释）、GLB/glTF 美术资源。角色、背包、装备、战斗均提供 C ABI / Emscripten WASM 接口。[Nautilus 的 ECS](games/nautilus/docs/README.md#现有调用关系) 仅用于游戏业务。通用模块无需依赖游戏的实体布局和调度方式。

## 本地构建（Ubuntu / Debian，离线依赖检查）

```bash
./scripts/linux/setup.sh --all  # 检查依赖，缺失时打印手动安装或下载命令
./scripts/linux/build.sh all
./scripts/linux/run_web.sh
```

所有项目脚本及 CMake 禁止自动下载或安装依赖。首次按检查结果手动执行命令，再重新构建；已存在的 SDK、Three.js、yaml-cpp 源码及 GLB 缓存会复用。详见 [本地依赖准备](scripts/local-dependencies.md)。GitHub 托管 CI 的独立环境准备步骤仍可联网，不属于本地构建脚本。

**综合 Demo：** http://localhost:8080/demo.html ，同屏操作 3D 角色、背包、装备和战斗结算。独立测试页仍可访问：`/`（角色）、`/inventory.html`（背包）、`/equipment.html`（装备）。

## 快速验证构建

安装 CMake 3.20+、支持 C++20 的编译器及 yaml-cpp 0.7+（Ubuntu/Debian：`sudo apt install libyaml-cpp-dev`），在 Linux/macOS（已安装 Make）仓库根目录运行：

```sh
cmake --preset dev
cmake --build --preset dev
ctest --preset dev
```

基础模块支持[独立构建](tests/standalone/README.md)。换装和交易由[组合层](modules/integration/README.md)协调。其他平台可用 `cmake -S . -B build/native`、`cmake --build build/native --config Debug`、`ctest --test-dir build/native -C Debug`。

## 网页角色测试

见 [Three.js / WASM 测试场景](engines/threejs/examples/README.md)，通过 GitHub Actions 构建和验证，可选部署到 GitHub Pages。页面只负责表现，C++ 核心执行角色逻辑。可从 [已通过测试的 CI 运行](https://github.com/wangshushadow-boop/gamekit/actions/runs/46394465705) 下载 gamekit-web 产物，解压后在该目录执行 `python3 -m http.server 8080`，浏览器访问 http://localhost:8080。

## 文档入口

- [总体架构与各层边界](docs/architecture.md)
- [项目演进与复用原则](docs/roadmap.md)
- [仓库级验证](tests/README.md)
- [AI / Codex 工作规则](AGENTS.md)

不预先选择开源许可证；待仓库所有者确定后再添加 LICENSE。第三方资源需记录来源及授权。

## 游戏业务与最终产品

[Nautilus 螺屿](games/nautilus/README.md) 在 C++ 业务层组合通用模块。[游戏设计](games/nautilus/docs/README.md#设计范围)说明多人动作、星球经营和探索的玩法目标与模块分工。[Three.js 网页端](engines/threejs/nautilus/)与 Godot 桌面端共用权威服务端和根目录资源库。网页构建并启动后访问 http://localhost:8080/nautilus/ 。

## Godot 原生客户端（首版）

本机开发先按[依赖准备](scripts/local-dependencies.md#nautilus-本机开发)配置缓存。Windows 双击 [run_nautilus_dev.cmd](scripts/windows/run_nautilus_dev.cmd)，Linux 运行 `bash scripts/linux/run_nautilus_dev.sh`，即可启动游戏、本机服务端和[网页调试工具](tools/config-editor/README.md)。**调试与普通游玩共用当前用户存档。**

[Godot Nautilus](engines/godot/nautilus/README.md) 提供 Windows 和 Linux x86_64 的 Godot 4.7.2 桌面适配。与 Three.js 网页端连接同一个 C++ 权威世界。Windows 导出程序为 `build/godot/dist/Nautilus.exe`。
