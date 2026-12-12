# Character C API

统一入口 [character_api.h](../include/gamekit/character/character_api.h)，实现为 character_api.cpp。原生动态库 gamekit_character_api（Linux .so、Windows .dll、macOS .dylib）；WASM 编译同一份源码。C++ 调用者也可直接使用 CharacterManager。

| 接口 | 含义 |
| --- | --- |
| character_create_context / character_destroy_context | 创建、释放独立管理器 |
| character_load_template | 加载 YAML 并注册模板 |
| character_create / character_create_batch | 单个/批量创建，返回真实 ID |
| character_destroy / character_get_count | 销毁、计数 |
| character_get_snapshot_stride / character_get_snapshots | 获取步长、按 ID 批量读取 |
| character_get_value | 按名称读取 CHARACTER_BASE、CHARACTER_EFFECTIVE 或 CHARACTER_RESOURCE |
| character_apply_resource_delta | 按资源名称增减，返回是否死亡 |
| character_set_level | 按等级更新基础值和有效值 |
| character_set_modifier / character_remove_modifiers | 按来源设置/删除属性修正 |
| character_set_transform | 设置位姿 |

ID 为 uint64_t、0 无效、同一 context 内不复用；不同 context 的 ID 不可混用。上下文非线程安全，调用者串行操作。所有字符串为 UTF-8，调用期间有效，不保存指针。C API 不向外抛异常；错误码见头文件。创建批量失败不保留已创建角色，成功后才写出 ID；死亡标记输出可传 NULL。

调用者分配 ID 数组和快照数组，至少 count 项，正确对齐且不重叠。批量读取成功表示整个调用有效，无效 ID 在对应行返回 error，不影响其他行；顶层失败时不使用输出。缓冲区归调用者，无内部指针或跨边界释放问题。count=0 时可传 NULL。get_count(NULL)=0；destroy_context(NULL) 安全，释放后句柄不得再使用。

批量快照仅包含 id、transform、level、alive 和 error。分配缓冲区须使用 `character_get_snapshot_stride`，属性修正按名称传入。原生调用方需要根据新头文件重新编译。Three.js 示例通过独立的 `demo_character_get_snapshots` 投影到 80 字节的面板行。
