# Spatial 设计

每个空间一个 `CellGrid<Policy>`。策略定义从 0 开始的枚举 Layer、图层总数 count（1 至 32）、默认查询掩码 default_mask 和编号校验 accepts(id, layer)。编号 0 无效。重复 put 更新位置和宿主槽位，同 ID 改层须先 erase。场景负责在对象移除或槽位变化后同步更新。

半径 0 表示米制直角坐标，正值表示以单位向量定位的球面。网格宽度与查询范围均以米计。bounds 和 nearby 按格粗筛，within 用弧长或欧氏距离精筛。结果按图层、槽位和 ID 排序。外部可用 configure 切换是否走索引，语义不变。
