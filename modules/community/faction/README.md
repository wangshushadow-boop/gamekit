# Faction 阵营关系

`FactionRelations` 回答“来源阵营怎样看待目标阵营”。仅依赖 C++20 标准库。角色属于哪个阵营、能否攻击或是否提供支援由宿主决定。

## 使用

```cpp
#include "gamekit/faction/faction.hpp"

bool guards_protect_traders() {
    using namespace gamekit::faction;
    const FactionRelations factions({"guards", "traders", "outlaws"}, {
        {"guards", "outlaws", Relation::hostile, Direction::both},
        {"guards", "traders", Relation::friendly}
    });
    return factions.relation("guards", "traders") == Relation::friendly;
}
```

第二条规则只让守卫视商人为友方。反向查询得到 `Relation::neutral`。已登记的同阵营默认友好。未知阵营一律中立，宿主可用 `contains(id)` 检查标识。构造时遇到非法标识、重复方向或未登记的引用会抛出 `std::invalid_argument`。在加载阶段建表，运行时复用。见[示例](demo/main.cpp)和[配置约束](docs/design.md)。

## 独立接入

复制本目录，通过 `add_subdirectory` 引入并链接 `gamekit::faction`。也可从仓库根目录运行以下命令。

```sh
cmake -S modules/community/faction -B build/isolated/faction -DCMAKE_BUILD_TYPE=Release
cmake --build build/isolated/faction --config Release
ctest --test-dir build/isolated/faction -C Release --output-on-failure
build/isolated/faction/faction_benchmark
```

多配置生成器将基准程序放在构建目录的 `Release/` 下。基准对 100 个阵营执行 100 轮全量有向查询，每轮 10,000 次。校验友好和敌对命中总数，输出每轮耗时的 p50、p95、p99，单位为微秒。
