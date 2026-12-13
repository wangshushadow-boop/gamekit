# Market 物品交易

每种物品与币种组合使用一份 `OrderBook`。先挂单，宿主再按需逐笔撮合。最优价格优先，同价按挂单顺序成交。卖出 5 件后若只成交 3 件，卖方撤单只能取回剩下的 2 件。

```cpp
#include "gamekit/market/market.hpp"

bool trade_ore(const std::function<bool(const gamekit::market::Trade&)>& settle) {
    using namespace gamekit::market;
    OrderBook ore;
    const auto sell = ore.place(1, Side::sell, 8, 5);
    const auto buy = ore.place(2, Side::buy, 10, 3);
    if (!sell || !buy || ore.match(settle) != MatchResult::filled) return false;
    return !ore.order(buy) && ore.cancel(sell, 1) == 2;
}
```

本例按先挂的卖单单价 8 成交。宿主在回调中协调 Economy 结算和库存交付，失败返回 false，双方订单保留原余量。见[余额不足后重试的示例](demo/main.cpp)和[接口与快照约束](docs/design.md)。

## 独立构建

只需 C++20 标准库。复制本目录后使用 `add_subdirectory` 并链接 `gamekit::market`，或在仓库根目录运行以下命令。

```sh
cmake -S modules/trade/market -B build/isolated/market -DCMAKE_BUILD_TYPE=Release
cmake --build build/isolated/market --config Release
ctest --test-dir build/isolated/market -C Release --output-on-failure
build/isolated/market/market_demo
build/isolated/market/market_benchmark
```

多配置生成器的可执行文件位于构建目录下的 `Release/`。基准共 100 轮，每轮从空簿挂入 1,000 单并撮合 500 笔，检查成交件数和剩余订单数，输出每轮耗时的 P50、P95 和 P99（毫秒）。

当前面向小型订单簿，单次挂单、撮合和撤单最坏为线性时间，快照恢复逐单检查本人反向订单，最坏为平方时间。仅提供原生 C++ 接口，税费、到期策略和跨语言绑定留给实际接入阶段。
