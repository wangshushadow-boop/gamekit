# Movement

移动、起跳、重力、位移仲裁与朝向计算。只依赖 common 的向量和数学函数。步进前校验提交端口，缺失时保留待处理请求。

- 目标 `gamekit::movement`
- [公开接口](include/gamekit/movement/controller.hpp)
- [设计与状态所有权](docs/design.md)
- [独立用例](tests/movement_test.cpp)

在仓库根目录仅构建该模块并验证。

```sh
cmake -S examples/standalone -B build/isolated/movement -DMODULE=movement
cmake --build build/isolated/movement
ctest --test-dir build/isolated/movement --output-on-failure
```
