# Simulation

固定步长、时钟快照恢复、错峰调度、执行预算与任务队列。使用 C++20 标准线程和 Threads::Threads。

时钟使用 `capture()` 与 `restore(snapshot)`。快照只适用于相同频率与步数上限。线程和待执行任务由宿主重建。

- 目标 `gamekit::simulation`
- [公开接口](include/gamekit/simulation/clock.hpp)
- [设计与状态所有权](docs/design.md)
- [独立用例](tests/simulation_test.cpp)

在仓库根目录仅构建该模块并验证。

```sh
cmake -S examples/standalone -B build/isolated/simulation -DMODULE=simulation
cmake --build build/isolated/simulation
ctest --test-dir build/isolated/simulation --output-on-failure
```
