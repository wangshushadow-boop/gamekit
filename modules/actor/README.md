# Actor

运行实体注册、只读编号、控制权切换与整表快照恢复。只使用 C++20 标准库。

通过注册表的 `acquire`、`release`、`assign` 改变控制权。已发布行的 `controller()` 只读。复制型行支持 `capture()`，独占资源由宿主解码后交给 `restore()`。

- 目标 `gamekit::actor`
- [公开接口](include/gamekit/actor/registry.hpp)
- [设计与状态所有权](docs/design.md)
- [独立用例](tests/actor_test.cpp)

在仓库根目录仅构建该模块并验证。

```sh
cmake -S examples/standalone -B build/isolated/actor -DMODULE=actor
cmake --build build/isolated/actor
ctest --test-dir build/isolated/actor --output-on-failure
```
