# Movement

提供重力积分、平移、曲线采样、冲量分步和位移限幅。宿主提供同一参考系下的向量，决定运动优先级并提交位移。

- 目标 `gamekit::movement`
- [运动计算](include/gamekit/movement/motion.hpp) · [曲线采样](include/gamekit/movement/curve.hpp)
- [设计与状态所有权](docs/design.md)
- [独立用例](tests/movement_test.cpp)

在仓库根目录仅构建该模块并验证。

```sh
cmake -S examples/standalone -B build/isolated/movement -DMODULE=movement
cmake --build build/isolated/movement
ctest --test-dir build/isolated/movement --output-on-failure
```
