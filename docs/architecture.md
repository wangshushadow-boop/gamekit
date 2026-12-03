# 总体架构

## 目标与边界

Game Kit 是可复用的游戏逻辑模块库，不是完整游戏引擎。每个模块独立构建和测试，采用明确的状态所有权，优先保证正确性、稳定接口及可测性能。游戏项目选择所需模块并负责组合和具体玩法。

```mermaid
flowchart TD
    G[具体游戏 / 组合层] --> A[引擎适配层：Three.js / 后续其他引擎]
    A --> I[C ABI / WASM 接口：按需实现]
    G --> M[原生 C++ 模块接口]
    I --> M
    M --> C[Character / Inventory / Equipment / Combat / AI / Economy]
    T[YAML 配置] --> C
    C --> S[状态快照 / 事件]
    S --> A
    R[独立美术资源] --> A
```

原生游戏也可直接通过 C++ 接口组合模块。配置加载与验证属于逻辑模块或组合层；实际渲染、动画、音频、UI、输入采集由引擎承担。模型资源不参与权威逻辑计算。

## 模块依赖与状态所有权

箭头表示调用者依赖提供者，依赖均为公开接口或轻量数据契约，而不是访问其他模块内部存储。

```mermaid
flowchart LR
    E[Equipment] --> C[Character]
    E --> I[Inventory]
    G[游戏业务 / 组合层] --> B[Combat]
    G --> C
    G --> E
    G --> AI[AI]
    EC[Economy] --> I
    P[Presentation] -. 读取状态 .-> C
    P -. 读取计算结果 .-> G
    P --> R[Assets]
```

| 模块 | 拥有的状态 | 不负责 |
| --- | --- | --- |
| Character | 角色 ID、基础属性、修正项、生命值、状态 | 战斗策略、模型实例 |
| Inventory | 物品定义与实例、容器、物品归属 | 装备规则、交易定价 |
| Equipment | 槽位映射、装备规则、耐久状态的规则 | 直接重复保存物品实例或角色最终属性 |
| Combat | 不可变规则配置；无运行时角色状态 | 战斗流程、时钟、状态写入，由游戏业务负责 |
| AI | 不可变规则配置；无运行时角色状态 | 行为状态机、导航执行、角色状态写入，由业务负责 |
| Economy | 货币、钱包、报价、交易流水 | 游戏交易权限、生产调度、直接访问其他模块私有存储 |
| Assets | 资源 ID、源文件、授权与导出元数据 | 游戏逻辑状态 |

装备与背包通过原子式操作维护物品的唯一归属；装备发出或提交带来源标识的属性修正，角色模块计算最终属性。Combat 接收数值输入、返回命中与伤害等计算结果；游戏组合层通过角色公开操作提交伤害，并调度 AI 与移动接口。跨模块事务由组合层发起，Equipment/Economy 使用 Inventory 的公开原子操作协调状态，任何失败必须无部分副作用或可回滚。具体游戏的数值和平衡规则放在模板或游戏项目，而非固定写入通用库。

## 运行模式

第一阶段：本地控制台 Demo 和原生 C++。第二阶段（有实际模块可演示时）：Three.js + WASM，通过批量状态快照和命令接口连接。多人在线时，权威模拟放在服务端，客户端仅做表现、插值及必要预测。网络协议、分布式架构、Unity/Unreal/Godot 适配均推迟，直到有真实需求。

## 性能设计

先实现可验证的最小正确版本，再通过基准测试决定 SoA、空间索引、多线程、ECS 是否必要。游戏组合层按需采用固定步进，渲染和逻辑频率解耦；Combat 本身没有时间循环。AI 感知、选敌、寻路、避让分别计时；避免逐实体跨语言调用和无界全量两两比较。对比优化必须采用同一输入、硬件、编译配置及随机种子。

## 不在当前范围

完整渲染引擎、自制通用 ECS、插件热加载、分布式世界、完整编辑器、所有引擎同时适配、通用物理引擎。只在多个模块出现可证明的共同需求后抽取 common。

## 目录与构建边界

- `modules/`：通用 C++ 能力及模块自身的原生 demo、测试、基准。
- `games/<game>/`：引擎无关 C++ 游戏业务、公开游戏级 API、配置模板、存档规则和原生测试；不含引擎适配、UI 或模型二进制。
- `assets/`：唯一资源库与 `catalog.yaml`，提供全局资源 ID、原始交换模型、来源、授权和完整性校验。游戏仅在 `templates/presentation.yaml` 中引用全局 ID 与表现尺寸、方向。
- `adapters/<engine>/common/`：可复用的引擎工具；Three.js 下包含模块 JS 绑定、WASM 构建与通用模型加载器。
- `adapters/<engine>/<game>/`：最终游戏的引擎实现、游戏级 WASM/API 适配、渲染、动画、UI、输入、平台存储及引擎回归测试。
- `examples/<module>/threejs/`：模块使用示例与测试，不依赖具体游戏。
- 根 CMake 装配原生库与游戏业务，Web 模式装配 adapters/threejs，由其选择通用与具体游戏目标；.github/workflows 仅负责 CI。

依赖方向：最终游戏适配 → 游戏业务 → 通用模块；最终游戏适配也使用通用引擎能力和统一资源库。games/ 不引用 adapters/，common 不引用任何具体游戏。发布路径仍为 build/web/site，原 /nautilus/、/demo.html 等 URL、存档键不变。

资源发布：`scripts/prepare_assets.py` 将游戏表现引用与全局资源目录解析为运行时 catalog.json；按引用校验并复制 GLB，复用旧缓存。构建工具输出手动下载命令但不执行。无需在浏览器解析 YAML，不新增 YAML 解析依赖。

## 公共输入配置

common/input 定义跨引擎物理键协议；games/<game>/config/input.yaml 定义该游戏动作及默认绑定；adapters/<engine>/common/input 负责键鼠映射、配置持久化和通用设置控件。最终游戏适配将动作转换为现有 C API 命令。游戏业务层不读取客户端键位配置。

## 空间查询与导航能力边界

common/include/gamekit/spatial 定义通用几何查询与局部导航契约，不实现物理或寻路；adapters/<engine>/common/spatial 提供引擎几何查询。Nautilus 保留球面业务坐标及局部方向意图，使用注入的同步 C ABI 提供者。无窗口验证使用游戏参考几何，不依赖引擎。首版不是全局路径规划系统，避免为球形世界提前引入平面 NavMesh。

## 引擎运动执行器（第一阶段）

`common/include/gamekit/spatial/types.h` 定义同步球面和径向运动提供者，游戏级 C ABI 注册；Godot 由 `adapters/godot/common/spatial/surface_motion.hpp` 执行实际移动、阻挡、滑动、局部绕障及跳跃积分。C++ 游戏层保留动作许可、速度、朝向意图、翻滚期望距离、球面业务坐标、存档和只读实际位姿镜像；不得在已注册提供者时再次积分。AI 可达性探测仍为只读几何查询。旅行和读档后继续使用同一提供者，出生/传送由游戏规则决定初始位置。Three.js 通过 WASM 注册 `adapters/threejs/common/spatial/surface-motion.mjs`，使用 Vector3/Line3 执行同一运动契约。原生无窗口使用原有参考执行器。当前两端实现基于各自向量与几何查询的球面足迹运动；Godot，尚未使用 CharacterBody3D、PhysicsServer3D 或动画 Root Motion 直接驱动。真实地形物理与客户端状态所有权迁移需独立验收，不能视为已完成。

## 战斗反馈边界（Nautilus P1）

游戏业务维护攻击时序、有效命中、硬直冷却、击退意图和结构化命中事件；Combat/Character 仍只负责数值计算和状态提交。Motion Provider 执行实际击退，Godot 通过事件驱动局部顿帧、受击姿势、倒地、镜头偏移、粒子和音效，不修改权威状态。事件队列有界且不进入存档，切换星球或读档重建会清空表现缓存。Three.js 后续补充表现层，不新增引擎依赖。
