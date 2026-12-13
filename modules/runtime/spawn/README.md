# Spawn 生成与刷新

仅依赖 C++20 标准库。按需使用限次选点、单点刷新或生成池。宿主提供随机样本、时钟、坐标和可用性查询，负责创建与回收实体。

## 使用

```cpp
#include "gamekit/spawn/spawn.hpp"

bool refresh() {
    using namespace gamekit::spawn;
    SpawnPool pool(1, {{1, 3}, {2, 1}}, {{10, 5}, {20, 2}});
    const auto entry = pool.choose(.8); // 样本位于后四分之一，选中条目 2。
    if (!entry || !pool.occupy(10, *entry, 0)) return false;
    if (!pool.release(10, 3)) return false;
    return !pool.available(10, 7) && pool.available(10, 8);
}
```

生成池参数依次是同时占用上限、条目编号和权重列表、点号和刷新延迟列表。上例在刻度 3 释放点 10，经过 5 个刻度可再次占用。独立的 `SpawnPoint` 只需传入刷新延迟。时钟由宿主统一推进，空闲期间无需逐步调用。

已有时钟的场景可直接用 `find_point({4096, 512}, candidate)`。前 512 次回调收到 `Attempt::preferred == true`，总计最多尝试 4096 次。回调返回 `std::optional<T>`，首个有效候选即为结果。通过 `fits_capacity(active, count, limit)` 检查一批新增数量是否超过上限。

见[示例](demo/main.cpp)和[状态、失败及恢复约束](docs/design.md)。

## 独立接入

将 `modules/runtime/spawn/` 复制到宿主工程，通过 `add_subdirectory` 加入并链接 `gamekit::spawn`。在仓库根目录可单独验证。

```sh
cmake -S examples/standalone -B build/isolated/spawn -DMODULE=spawn -DCMAKE_BUILD_TYPE=Release
cmake --build build/isolated/spawn --config Release
ctest --test-dir build/isolated/spawn -C Release --output-on-failure
build/isolated/spawn/spawn/spawn_benchmark
```

多配置生成器的程序位于 `spawn/Release/`。独立基准对一万个点运行一百轮选择、占用、释放和冷却检查，校验条目分布并报告总耗时。
