# Character C API

统一入口 [character_api.h](../include/gamekit/character/character_api.h)，实现为 character_api.cpp。原生动态库 gamekit_character_api（Linux .so、Windows .dll、macOS .dylib）；WASM 编译同一份源码。C++ 调用者也可直接使用 CharacterManager。

| 接口 | 含义 |
| --- | --- |
| character_create_context / character_destroy_context | 创建、释放独立管理器 |
| character_load_template | 加载 YAML 并注册模板 |
| character_create / character_create_batch | 单个/批量创建，返回真实 ID |
| character_destroy / character_get_count | 销毁、计数 |
| character_get_snapshot_stride / character_get_snapshots | 获取步长、按 ID 批量读取 |
| character_apply_health_delta / character_apply_stamina_delta | 生命/体力增减 |
| character_set_modifier / character_remove_modifiers | 按来源设置/删除属性修正 |
| character_set_transform | 设置位姿 |

ID 为 uint64_t、0 无效、同一 context 内不复用；不同 context 的 ID 不可混用。上下文非线程安全，调用者串行操作。所有字符串为 UTF-8，调用期间有效，不保存指针。C API 不向外抛异常；错误码见头文件。创建批量失败不保留已创建角色，成功后才写出 ID；死亡标记输出可传 NULL。

调用者分配 ID 数组和快照数组，至少 count 项，正确对齐且不重叠。批量读取成功表示整个调用有效，无效 ID 在对应行返回 error，不影响其他行；顶层失败时不使用输出。缓冲区归调用者，无内部指针或跨边界释放问题。count=0 时可传 NULL。get_count(NULL)=0；destroy_context(NULL) 安全，释放后句柄不得再使用。

快照步长 80 字节：id 0、transform 8、base_attributes 24、effective_attributes 44、health 64、stamina 68、alive 72、error 76。单位米、弧度，Y 向上，右手系。字符串元数据不在热路径快照内；当前调用者通过创建时的模板 ID 关联资源和角色类型。后续确有需求再加入元数据查询接口。WASM 使用 BigInt 保留 uint64_t 精度，以 DataView 读取小端布局，不能用 float 存 ID。

当前为 v0.1 公共接口基线，不承诺跨版本二进制兼容；Unity P/Invoke、Godot GDExtension、Unreal 插件按需求实现，不重复业务逻辑。
