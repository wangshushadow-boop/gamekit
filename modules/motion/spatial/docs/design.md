# Spatial 设计

每个空间一个 `SpatialIndex<Layers, Data>`。策略定义从 0 开始的枚举 Layer、图层总数 count（1 至 32）和默认查询掩码 default_mask。可提供 `accepts(id, layer)` 校验编号。编号 0 无效。重复 `put` 更新位置和附加数据，同一编号改层须先 `erase`。更新失败应保留原记录。

`CartesianSpace` 使用米制坐标，`SphericalSpace` 使用单位方向和正的球面半径。`box_candidates` 和 `range_candidates` 按格粗筛，`bounds` 和 `within` 分别按包围盒和实际距离精筛。`nearest` 同距时取较小编号。仅当策略提供 `less` 时对查询结果排序。通过 `configure` 切换索引或修改格宽后，精筛结果集合应保持一致。

## 平面候选筛选

`query_targets` 接收 XZ 平面上的圆形或扇形、候选数组和等长的输出掩码。宿主提供候选及非零 ID，可以独立调用或在网格粗筛后调用。函数按输入顺序输出 0/1，保留重复项，不读取阵营或角色状态。

坐标和半径按米计，必须有限，半径非负。圆形忽略朝向。扇形要求有限非零方向，半角范围为 0 到 180 度。原点、半径边界和角度边界均计入。参数错误返回 `SPATIAL_INVALID_ARGUMENT` 并保留原输出。

C 接口为 `spatial_query_targets`。查询结构占 28 字节，候选占 16 字节，输出每项 4 字节。Web 端用独立的 `spatial.wasm` 和 `SpatialClient.query` 读取布尔掩码。

## 几何查询与局部移动

[查询契约](queries.md)由 Spatial 导出。宿主提供查询函数、用户数据和障碍快照，调用期间保证其有效。查询失败时按阻挡处理。实际移动由宿主提交，模块不持有场景或引擎实例。
