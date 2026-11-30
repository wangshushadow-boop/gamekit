# 角色模块 v0.1

玩家与 NPC 共用本模块。C++20，不依赖游戏引擎和其他业务模块；只管理角色数据，不执行 AI、寻路、战斗规则或渲染。

## 结构

- `character_types.hpp`：公共数据类型，配置字段同名。
- `character_manager.hpp/.cpp`：模板注册、角色创建/查询/销毁、属性和状态管理。
- `template_loader.hpp/.cpp`：yaml-cpp 解析和校验。

## 数据

`CharacterDefinition` 与 YAML 一一对应：`schema_version`、`id`、`name`、`faction`、`attributes`、`presentation`，其中 attributes 与 presentation 的子字段也保持同名。运行时的 `CharacterSnapshot` 额外包含实例 ID、模板 ID、位姿、基础/有效属性、当前生命/体力和存活状态；不将运行时状态混入模板。

| 字段 | 规则 |
| --- | --- |
| schema_version | 整数 1 |
| id/name | 非空；id 为 ASCII 字母、数字、下划线、点、连字符 |
| faction | 默认 neutral，可在创建时覆盖 |
| attributes.max_health | 有限数值，至少 1 |
| attributes.max_stamina / attack / defense | 有限非负数 |
| attributes.movement_speed_mps | 有限非负数，米/秒 |
| presentation.asset_id | 可省略，只引用美术资源 ID |

五个属性均必填。未知键、重复键、缺失必填键、非法类型/值、重复模板 ID 拒绝。数字或布尔形式的文本请加引号。UTF-8 YAML 配置字段附中文注释；每个文件一个模板。参考 [步兵](../templates/example.yaml) 和 [弓兵](../templates/archer.yaml)。

## 接口与规则

| 接口 | 说明 |
| --- | --- |
| load_template / register_template | 读取配置、注册不可变定义 |
| create / create_batch / destroy | 创建、批量创建、销毁 |
| get_snapshot / get_snapshots | 值拷贝，批量查询保持输入顺序，无效 ID 单项报错 |
| set_modifier / remove_modifiers | 来源、属性、运算唯一，重复设置替换，移除指定来源 |
| apply_health_delta / apply_stamina_delta | 增减当前值，限制在有效上限内 |
| set_transform | 更新位置（米）、yaw_rad（弧度），右手系、Y 向上、零朝向 +Z |

有效属性 = (基础值 + 加法修正之和) × 乘法修正之积，再按属性下限夹紧。乘数非负，计算使用 double 中间值，结果须能表示为有限 float。修正后最大值下降仅夹紧当前值，不自动补满。死亡由生命值归零触发一次，不支持复活；死亡后禁止生命、体力和位姿更新，仍可查询、修正属性或销毁。

角色 ID 从 1 单调分配，不复用；0 无效，耗尽时报错。使用 vector 存储实例、哈希表索引，swap-remove 删除；模板定义共享。非法业务输入返回 CharacterError，不改变状态；内存分配异常由 C++ 抛出，批量创建回滚已创建实例。初期串行调用，不承诺线程安全。返回值不暴露内部引用。暂不引入 ECS、事件总线、自动更新、热加载。

组合模块使用 replace_modifiers 一次替换同来源全部修正，避免中间状态反复夹紧。claim/release_claim 管理独占绑定，绑定角色不能直接销毁；普通 C API 保持兼容。

## 跨引擎接口

`character_api.h/.cpp` 提供统一 C ABI：独立管理器句柄、uint64_t ID、调用者分配的固定 80 字节数值快照及错误码。原生动态库与 WASM 共用实现。详见 [C API](c-api.md)。

## 验证

核心测试覆盖创建/删除、无效 ID、批量读取、属性叠加/撤销、死亡及非法输入。YAML 测试覆盖两个示例及非法配置；控制台 Demo 展示角色状态变更。基准分别测 100 / 1,000 / 10,000 个角色。实际测试环境与结果见 [测试记录](verification.md)，未通过完整 CMake/CTest 前不发布正式版本。
