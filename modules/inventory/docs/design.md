# 背包模块 v0.1

独立管理物品定义、实例及容器归属，不依赖角色或装备。配置字段与 C++ 同名，YAML UTF-8 中文注释。

- ItemDefinition：schema_version、id、name、category、max_stack、unit_weight_g。ID 等标识最多 63 个 ASCII 字符；整数重量以克计，max_stack > 0。
- ItemInstance：uint64_t id、definition_id、quantity；一个实例只属于一个容器；同一 Context 内 ID 不复用。
- InventorySnapshot：id、max_slots、max_weight_g、weight_g、items。每个堆占一个槽；重量上限允许为 0（只能装零重量物品）。初期 vector 存物品，unordered_map 管容器和定义，不引入 ECS。

| 操作 | 规则 |
| --- | --- |
| create / destroy | 创建容器；仅空容器允许销毁 |
| add | 同定义自动填充现有堆，再创建新堆；容量或重量不足时全部拒绝 |
| remove | 精确移除数量，清空时删除实例 |
| split | 拆出新堆，必须留有源堆剩余数量和空槽 |
| merge | 同定义合并，超过最大堆叠的数量保留在源堆 |
| transfer | 目标须有空槽，完整转移保持原 ID，部分转移生成新 ID；不自动合并 |
| get_snapshot | 值拷贝，不暴露内部存储 |

独立 InventoryManager 可以使用同一个 ItemIdSequence 分配不重复的物品编号。默认每个管理器拥有自己的序列。共享序列只保证并发发号安全，每份库存仍由单个写入方操作。批量事务在候选校验后预留编号，外部提交拒绝时不发布物品，预留编号允许留空。恢复时须先设置下一可用编号，跨库存重复检查由组合层负责。

明确创建与消耗物品由调用者授权，转移、拆分、合并不得增发。业务失败无副作用，C++ 分配异常由 C API 捕获。重量以 uint64_t 校验上限，数量使用 uint32_t。初期串行调用。

统一 C API 使用 opaque context、64 位 ID、显式错误码及调用者分配的缓冲区。inventory_info 为 32 字节；inventory_item_snapshot 为 88 字节（id 0、quantity 8、max_stack 12、unit_weight_g 16、slot_index 20、definition_id 24）。调用者先 get_info 再 get_items，缓冲区不足不写入。文本 UTF-8，definition_id 固定 64 字节含 NUL。WebAssembly 使用 BigInt、DataView；原生 C API 与 WASM 共用实现。

控制台及网页分别验证两容器操作；随机固定种子测试总量守恒，基准测量 100 / 1000 / 10000 对容器的组合操作。

## P3 组合扩展

claim/release_claim 管理独占绑定；create_reserved/destroy_reserved 管理保留容器；exchange_items 对两个容器先准备完整实例双向交换，校验容量与重量后调用不重入的外部提交回调，成功后无异常提交。普通 C API 无新增写入保留容器的入口，原有接口保持兼容。详见 [装备设计](../../equipment/docs/design.md)。

## 固定格子与多容器

ItemInstance.slot_index 为固定位置，不随删除压缩。新堆分配首个空格。add_at 严格恢复指定格，move_item 支持空格移动、不同物品交换及同定义部分合并；跨容器重量、容量和实例归属原子校验。exchange_items 支持指定目标格，默认优先复用被交换出的格子。

## 批量提交与恢复

`apply_batch` 只为涉及的容器准备副本，校验完全部扣减和新增后才执行外部提交。回调须原子且不可重入。失败不会发布候选物品。C 接口可调用 `inventory_move_item` 指定目标格。

`capture` 返回容器、保留和绑定集合及编号水位。`restore` 在已注册模板的空管理器中校验实例唯一性、格位、堆叠、总重和引用。共享序列需宿主预先初始化，恢复不会回退它。宿主负责一起恢复关联的绑定关系。物品图标由展示层按定义 ID 查找。
