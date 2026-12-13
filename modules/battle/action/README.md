# Action

独立的 C++20 头文件库，仅依赖标准库。宿主提供动作编号、实时标签、时长和输入意图，负责时间推进、资源校验、扣费和业务效果。

通过 [gamekit/action/action.hpp](include/gamekit/action/action.hpp) 使用全部接口，或单独包含需要的组件。CMake 目标为 `gamekit::action`。

- `ActionGroups<Intent>` 管理单组动作，`ActionGroups<Intent, N>` 使用同一套接口管理多组动作。
- `Policy` 根据标签和冲突决定准入，`CancelWindow` 描述允许打断的时间范围。
- `Timeline` 记录动作实例和进度，`PriorityBuffer` 保留一个优先级最高的意图。
- `capture()` 和 `restore()` 保存、恢复整组状态，`rewind()` 回退当前实例的进度。

[设计说明](docs/design.md) · [示例](demo/main.cpp) · [单元测试](tests/action_test.cpp) · [性能基准](tests/action_benchmark.cpp)

示例目标为 `action_demo`，CTest 用例为 `action.demo` 和 `action.core`。基准目标 `action_benchmark` 单独运行。
