# Population 人口与就业

仅依赖 C++20 标准库。每个聚居地独立统计累计迁入、累计迁出、现有人口、已就业和未就业人数。所有岗位共享未就业人口，分配失败时保留原状态。

```cpp
#include "gamekit/population/population.hpp"

bool staff_workshop() {
    gamekit::population::Population town;
    if (!town.move_in(12) || !town.set_capacity(1, 8)) return false;
    if (!town.assign(1, 8) || !town.move_out(2)) return false;
    return town.stats().unemployed == 2;
}
```

迁入 12 人，8 人上岗，2 人迁出，剩余 2 人待业。已就业居民须先调用 `unassign` 离岗才能迁出。宿主决定岗位分配顺序。详见[两类岗位示例](demo/main.cpp)与[设计约束](docs/design.md)。

## 独立接入

复制本目录，使用 `add_subdirectory` 加入工程并链接 `gamekit::population`。也可在仓库根目录运行以下命令。

```sh
cmake -S modules/world/population -B build/isolated/population -DCMAKE_BUILD_TYPE=Release
cmake --build build/isolated/population --config Release
ctest --test-dir build/isolated/population -C Release --output-on-failure
build/isolated/population/population_demo
build/isolated/population/population_benchmark
```

多配置生成器的可执行文件位于构建目录下的 `Release/`。基准预设 32 类岗位，共 100 轮，每轮循环 10,000 次，每次 10 人迁入、上岗、离岗、迁出。每轮核对累计迁移与就业统计，输出单轮耗时的 P50、P95、P99（毫秒）。
