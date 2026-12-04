# 装备模块 v0.1

连接 Character 与 Inventory，不复制角色属性或物品实例。支持主手、副手、头部、胸部、腿部、脚部、戒指七个固定槽位；主手支持武器和工具。所有装备必须对应已注册、不可堆叠的物品（max_stack=1）。

## 数据与接口

- EquipmentDefinition：schema_version、id、item_definition_id、slot、modifiers，逐级对应 YAML。修正项为 attribute、operation、value；支持 add/multiply，不允许重复属性与运算组合。每个物品定义仅对应一个装备规则。
- EquipmentLoadout：character_id、inventory_id、items（固定七槽，0 表示空槽）；物品真实归属保存在 Inventory 的保留容器，普通背包增删、转移、销毁不能修改该容器。
- EquipmentManager 借用既有角色和背包管理器，不依赖引擎。角色和背包采用独占绑定；绑定期间不可销毁或重复绑定。

| 操作 | 规则 |
| --- | --- |
| register_template / load_template | 注册装备规则，校验引用、槽位及修正 |
| attach / detach | 绑定角色和背包；卸下全部装备才可解绑 |
| equip | 空槽穿戴，从背包移动完整实例 |
| unequip | 装备返回绑定背包，满槽或超重时失败 |
| swap | 已占用槽位换装，旧装备与新装备原子交换 |
| get_loadout | 返回值快照，不暴露内部状态 |

穿戴和换装要求角色存活；死亡角色可以卸下装备。装备来源 ID 由保留容器 ID 与槽位组成，同槽换装一次替换全部修正；不得由外部直接覆盖 equipment.* 来源。完整转移保留实例 ID，不自动合并。

## 一致性

Inventory::exchange_items 先对两个容器副本完成完整实例双向交换、容量及重量校验，然后调用 Character::replace_modifiers 一次替换修正并计算属性；属性失败时不提交容器。回调成功后只做不抛异常的容器移动和槽位 ID 赋值。调用者串行执行；回调不可重入 InventoryManager。该接口仅供组合模块使用，不开放为普通跨语言背包操作。

C++ 调用者在销毁装备管理器前必须卸下装备并解绑，或者同时销毁整个游戏会话。C API Context 借用现有 character_context 与 inventory_context；二者必须比 equipment_context 活得更久。equipment_destroy_context 在存在绑定时拒绝销毁。不要直接调用 C++ release_claim 或 destroy_reserved 绕过组合层。

## C API

[公开头文件](../include/gamekit/equipment/equipment_api.h) 提供独立 Context、UTF-8 路径、uint64_t ID、显式错误码、72 字节快照（character_id 0、inventory_id 8、items 16）。原生 C API 与 WASM 使用同一实现。原生三模块须使用兼容的编译器、标准库与运行时；其他引擎适配按需验证。网页组合场景将三个模块编译进同一 WASM，不跨独立 WASM 实例传递 Context。

## 验收

核心、YAML、C API、控制台、Node WASM、浏览器及 100/1000/10000 角色穿脱换装基准。覆盖错槽、重复绑定、满槽/超重卸下、满槽换装、属性失败、100 次重复穿脱及物品 ID 保留。以实际 CI 结果为准。

耐久、强化、套装、随机词条、模型挂点、复杂双持和持久化不在本版。

多背包由业务校验容器归属后调用 equip_from / unequip_to；换装返回来源背包原格，指定卸下位置为空才成功。继续复用原子交换与属性事务，不改变角色模块。
