# Spatial

稀疏三维网格、球面与直角坐标范围查询、XZ 平面圆形与扇形筛选。网格依赖 common 的向量和数学函数，平面筛选仅依赖标准库。

网格是派生索引。宿主保存实体和位置，并通过 `put` 重建网格，不单独存储网格快照。

- 目标 `gamekit::spatial`
- [同步几何查询与局部移动契约](docs/queries.md)
- [空间索引接口](include/gamekit/spatial/spatial_index.hpp)
- [平面候选筛选](include/gamekit/spatial/target_query.hpp) 和 [C 接口](include/gamekit/spatial/spatial_api.h)，原生动态库目标为 `gamekit::spatial_api`，可用 `GAMEKIT_SPATIAL_API=OFF` 关闭
- [设计与状态所有权](docs/design.md)
- [独立用例](tests/spatial_test.cpp)

在仓库根目录仅构建该模块并验证。

```sh
cmake -S tests/standalone -B build/isolated/spatial -DMODULE=spatial
cmake --build build/isolated/spatial
ctest --test-dir build/isolated/spatial --output-on-failure
```
