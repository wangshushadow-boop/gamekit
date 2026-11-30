# 角色模块设计 v0.1

状态：P1.1 设计基线，尚未实现。目标：一个可独立编译、测试、复用的 C++20 角色状态库，不依赖任何游戏引擎或其他业务模块。

## 1. 范围

角色模块只管理角色的定义、实例 ID、属性、生命值、体力、位置、阵营和生存状态。其他模块通过公共接口读取状态或提交变更。伤害公式、装备槽、敌友判断、寻路、物理、动画、等级、技能、网络、存档均不属于本版。阵营只是标识；阵营关系由游戏组合层决定。

## 2. 最小实现结构

```text
include/gamekit/character/
  character_types.hpp    # 公共数据类型、错误枚举
  character_manager.hpp  # 创建、查询、更新接口
  template_loader.hpp    # YAML 加载接口
src/
  character_manager.cpp  # 实例管理、属性、状态
  template_loader.cpp    # YAML 解析与校验
templates/
  example.yaml           # 基础步兵
  archer.yaml            # 弓兵
tests/
benchmarks/
demo/
```

初期不拆分独立属性管理器、状态机、事件总线、插件、ECS 等。使用标准容器与 RAII；建议模板表使用 unordered_map，实例存储使用 vector + ID 到索引映射，删除用 swap-remove 并维护映射。实例内使用固定大小的属性数组；模板字符串不在每个实例重复复制。没有基准证据前不引入 SoA、内存池或多线程。

## 3. 数据模型

| 类型 | 字段/含义 |
| --- | --- |
| CharacterId | uint64_t，0 无效；在一个 Manager 生命周期内单调分配，不复用，溢出拒绝创建 |
| CharacterDefinition | 不可变模板：schema_version、id、name、基础属性、默认阵营、资源 ID |
| CharacterState | 实例 ID、模板引用、阵营、位置/朝向、当前生命与体力、属性修正 |
| Attributes | 固定五项：max_health、max_stamina、attack、defense、movement_speed_mps |
| Modifier | source_id、属性枚举、操作 add 或 multiply、数值 |
| Transform | x/y/z（米）、yaw_rad（弧度）；右手系 Y 向上，零朝向 +Z，正角按右手规则 |
| CharacterSnapshot | 只读值拷贝：实例 ID、模板 ID、阵营、位姿、基础和有效属性、生命/体力及 alive 状态 |
| CharacterError | 无效 ID、未知模板、非法参数、重复模板、ID 耗尽、状态不允许、解析/IO 错误 |

属性与生命值采用 float；全部数值须有限。max_health >= 1；max_stamina、attack、defense、movement_speed_mps >= 0。初始生命和体力默认满值；初始位置和朝向默认零。阵营默认 neutral，可在创建时覆盖。模板注册后不修改或卸载（本版无热更新）。

## 4. 属性与状态规则

- 每个角色的属性修正以 (source_id, attribute, operation) 唯一标识；重复设置为替换，不累加重复项。移除一个来源时删除该来源所有修正。
- 有效值 = (基础值 + 所有 add 值之和) × 所有 multiply 值之积，然后按属性下限夹紧；multiply 为非负有限数，add 可为负；按 source_id 固定顺序计算，非有限中间/最终结果拒绝更新。没有修正时有效值等于基础值。
- 有效最大生命/体力变动后，当前值只向下夹紧，不自动补满。
- 生命、体力变更均采用 delta，并夹紧到 [0, 有效最大值]；非有限输入拒绝。大幅 delta 应先在更宽数值类型中计算后夹紧，避免溢出。
- alive = health > 0；生命首次变为 0 返回死亡转换标记；死亡后不得再修改生命、体力或位姿，不支持复活。属性修正不改变死亡状态。销毁与死亡不同，死亡实例仍可查询和销毁。
- 无效操作返回错误且不改变业务状态；查询返回值或批量快照，不暴露内部容器引用。初期单线程，由调用者串行调用，不承诺线程安全。

## 5. 最小 C++ 公共接口（设计草案）

以下为语义接口，不要求实现前引入通用 Result 框架。C++20 可使用小型本地结果类型或显式错误枚举加输出参数，禁止异常跨未来 C ABI 边界。

| 操作 | 输入 | 输出与约束 |
| --- | --- | --- |
| load_template | YAML 文件路径 | 定义或错误；不修改 Manager |
| register_template | CharacterDefinition | 成功/错误；重复 ID 拒绝 |
| create | 模板 ID、可选阵营/初始位姿 | 新角色 ID 或错误 |
| destroy | 角色 ID | 成功/错误；旧 ID 永久失效 |
| get_snapshot | 角色 ID | 值快照或错误 |
| get_snapshots | ID 列表 | 按输入顺序返回对应结果；无效 ID 单项报错 |
| create_batch | 模板 ID、数量 | 全成功或全失败；失败不留下可访问角色 |
| set_modifier | 角色 ID、Modifier | 成功/错误；替换或新增 |
| remove_modifiers | 角色 ID、source_id | 成功/错误；来源不存在时为成功无变化 |
| apply_health_delta | 角色 ID、delta | 成功/错误、变更后生命值、是否首次死亡 |
| apply_stamina_delta | 角色 ID、delta | 成功/错误、变更后体力 |
| set_transform | 角色 ID、Transform | 成功/错误；只写状态，不模拟运动 |

不提供每帧自动 update：本版无随时间自动变化的属性，游戏调用者负责调度。批量读取先实现简单循环；后续由基准决定是否另增批量写入。死亡标记随调用结果返回，不提前建立事件总线。

## 6. YAML 配置

全部游戏业务配置采用 YAML（UTF-8），每个字段含中文注释，说明含义、单位及必要约束；CMake 等工具文件保留原生格式。建议使用 yaml-cpp，实际接入时说明依赖版本和许可证。

见 [基础步兵](../templates/example.yaml) 和 [弓兵](../templates/archer.yaml)。

schema_version 必须为整数 1；id/name 为非空字符串；五项属性必须存在并为符合范围的有限数值。faction 缺省 neutral，presentation.asset_id 可省略（空引用），其余必填字段缺失报错；未知字段、重复键、重复模板 ID、错误类型或不支持的 schema_version 拒绝。ID 使用非空 ASCII 字母、数字、下划线、点或连字符。加载一次后使用内存中定义，不在热循环解析。暂不支持继承、脚本、热加载或自动生成 Schema。资源 ID 仅保留字符串，不检查美术文件是否已存在。

## 7. 开发与验收

按以下顺序完成，不并行扩展其他模块：

1. 公共类型、Manager 和基本创建/查询/销毁；先写测试。
2. 属性修正、生命/体力、死亡和位姿更新；测试不变量和失败无副作用。
3. YAML 加载及校验，加载两种示例；测试缺字段、未知字段、重复键/ID、非法数值和版本。
4. 批量操作、控制台 Demo（创建两种角色、展示修正、扣血、死亡、销毁），不依赖图形引擎。
5. Release 基准：100 / 1,000 / 10,000 角色；测创建、读取、更新、销毁耗时及内存，记录环境、命令、样本数和 p50/p95/p99。只优化实际瓶颈。
6. CMake 原生构建、CTest 全通过、文档与配置一致后，才评审发布 character-v0.1.0。

重点用例：旧 ID 失效、swap-remove 映射正确、同来源修正替换和移除、不同来源叠加、乘法为零、非有限数值拒绝、最大值下降、死亡只触发一次、死亡后变更拒绝、批量失败不留下角色、批量快照顺序和单项错误。

本版不要求 C ABI、WASM、Three.js Demo 或所有引擎适配。接口验证后再按实际需求实现。性能容量不预先承诺；本文件是设计基线，不是测试报告。
