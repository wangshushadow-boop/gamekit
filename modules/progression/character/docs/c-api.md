# Character C API

[公开头文件](../include/gamekit/character/character_api.h) · [实现](../src/character_api.cpp) · [调用示例](../tests/character_api_test.c)

| 接口 | 含义 |
| --- | --- |
| `character_create_context` / `character_destroy_context` | 创建和释放独立管理器 |
| `character_load_template` | 加载 YAML 并注册模板 |
| `character_create(ctx,id,definition_id,faction)` | 使用宿主编号创建角色 |
| `character_create_batch(ctx,ids,count,definition_id,faction)` | 使用宿主提供的编号数组整批创建 |
| `character_destroy` / `character_get_count` | 销毁和计数 |
| `character_get_snapshot_stride` / `character_get_snapshots` | 获取行大小和按编号批量读取 |
| `character_get_value` | 按名称读取基础属性、最终属性或资源 |
| `character_apply_resource_delta` | 增减指定资源，可选输出本次是否死亡 |
| `character_set_level` | 更新等级并重算属性 |
| `character_set_modifier` / `character_remove_modifiers` | 设置单项修正和移除指定来源 |

编号为非零 `uint64_t`，在同一上下文内唯一。重复编号返回 `CHARACTER_DUPLICATE_ID`。批量创建失败时不保留本批角色。阵营为 `NULL` 或空字符串时使用模板默认值。所有字符串使用 UTF-8，只在本次调用中借用。宿主串行操作上下文，异常不会穿过 C 接口。

调用方分配编号和快照数组，至少有 `count` 项，正确对齐且互不重叠。数量为零时数组可传 `NULL`。批量读取按输入顺序返回，每行只包含 `id`、`level`、`alive` 和 `error`。无效编号只影响对应行。顶层失败时不使用输出。

快照步长以 `character_get_snapshot_stride()` 为准。原生调用方和 WASM 须与当前头文件一起编译。Three.js 示例使用独立的 `demo_character_get_snapshots` 生成每行 64 字节的数值面板，位姿由示例场景持有。
