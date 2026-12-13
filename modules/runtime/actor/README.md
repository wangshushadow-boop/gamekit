# Actor

管理运行时实体的身份、生命周期和控制权。纯 C++20 头文件库，目标为 `gamekit::actor`。

默认无人控制。宿主显式指定 AI，或通过注册表绑定玩家与会话。使用 `find(id)`、`find_by_session(session)` 取得实体。注册表写操作返回 `bool`，校验失败保留原表。

- [基础类型](include/gamekit/actor/types.hpp) · [控制权](include/gamekit/actor/controller.hpp) · [运行实体](include/gamekit/actor/runtime.hpp) · [注册表](include/gamekit/actor/registry.hpp)
- [设计与状态归属](docs/design.md) · [示例](demo/main.cpp) · [独立用例](tests/actor_test.cpp) · [基准](tests/actor_benchmark.cpp)

在仓库根目录仅构建该模块并验证。

```sh
cmake -S examples/standalone -B build/isolated/actor -DMODULE=actor
cmake --build build/isolated/actor
ctest --test-dir build/isolated/actor --output-on-failure
```
