# Spatial 设计

每个空间一个 `CellGrid<Policy>`。策略定义从 0 开始的枚举 Layer、图层总数 count（1 至 32）、默认查询掩码 default_mask 和编号校验 accepts(id, layer)。编号 0 无效。重复 put 更新位置和宿主槽位，同 ID 改层须先 erase。场景负责在对象移除或槽位变化后同步更新。

半径 0 表示米制直角坐标，正值表示以单位向量定位的球面。网格宽度与查询范围均以米计。bounds 和 nearby 按格粗筛，within 用弧长或欧氏距离精筛。结果按图层、槽位和 ID 排序。外部可用 configure 切换是否走索引，语义不变。

## 平面候选筛选

`query_targets` 接收 XZ 平面上的圆形或扇形、候选数组和等长的输出掩码。宿主提供候选及非零 ID，可以独立调用或在网格粗筛后调用。函数按输入顺序输出 0/1，保留重复项，不读取阵营或角色状态。

坐标和半径按米计，必须有限，半径非负。圆形忽略朝向。扇形要求有限非零方向，半角范围为 0 到 180 度。原点、半径边界和角度边界均计入。参数错误返回 `SPATIAL_INVALID_ARGUMENT` 并保留原输出。

C 接口为 `spatial_query_targets`。查询结构占 28 字节，候选占 16 字节，输出每项 4 字节。Web 端用独立的 `spatial.wasm` 和 `SpatialClient.query` 读取布尔掩码。
