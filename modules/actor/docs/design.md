# Actor 设计

Runtime 保存非零实体编号和控制关系。ControllerBinding 允许 AI、无人、玩家三种控制状态。宿主分配唯一会话号，由 acquire 和 release 校验身份，旧会话不能释放当前控制。跨实体登录排他性和具体离线策略由宿主维护。

Registry<Row> 连续存储可无异常移动的行。预留槽位通过 assign_id 登记，已登记编号只通过该方法更换。新行使用 append 或 insert，离开调用 erase。重编号时可提供 noexcept 的 on_reassign 清理瞬时结果。增删后旧引用和槽位可能失效，跨帧用 index_of 解析 ID。
