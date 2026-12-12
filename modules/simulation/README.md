# Simulation

固定步时钟、错峰调度和每轮执行预算。宿主提供时间和任务，决定调用顺序。

| 构建目标 | 接口 | 依赖 |
| --- | --- | --- |
| `gamekit::simulation` | [Clock](include/gamekit/simulation/clock.hpp)、[due](include/gamekit/simulation/scheduler.hpp)、[Budget](include/gamekit/simulation/budget.hpp) | C++20 头文件库 |
| `gamekit::simulation_executor` | [Executor](include/gamekit/simulation/executor.hpp) | 可选，使用系统线程库 |

[设计与状态归属](docs/design.md) · [示例](demo/main.cpp) · [核心用例](tests/simulation_test.cpp) · [执行器用例](tests/executor_test.cpp) · [基准](tests/simulation_benchmark.cpp)

在仓库根目录独立构建核心。需要执行器时，在配置命令中加上 `-DGAMEKIT_SIMULATION_EXECUTOR=ON`。根工程构建 Nautilus 时自动启用执行器。

```sh
cmake -S examples/standalone -B build/isolated/simulation -DMODULE=simulation
cmake --build build/isolated/simulation
ctest --test-dir build/isolated/simulation --output-on-failure
```
