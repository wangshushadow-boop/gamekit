# Contract 委托履约

每个 `Contract` 对应一份已签订的定量委托，仅依赖 C++20 标准库。宿主先推进绝对模拟刻度，再按交付编号提交数量。首次足额交付返回 `fulfilled`，到期仍欠交返回 `breached`。

```cpp
#include "gamekit/contract/contract.hpp"

bool ship_goods() {
    using namespace gamekit::contract;
    // 委托 1，委托方 10，承接方 20，要求交付 5 件，交付窗口为 [0, 8)。
    Contract order({1, 10, 20, 5, 0, 8});
    if (order.deliver(20, 101, 2) != DeliveryResult::accepted) return false;
    if (order.advance(7) != AdvanceResult::accepted) return false;
    if (order.deliver(20, 101, 2) != DeliveryResult::duplicate) return false;
    return order.deliver(20, 102, 3) == DeliveryResult::fulfilled;
}
```

只有 `accepted` 和 `fulfilled` 两种交付结果增加进度。重试时必须沿用原交付编号。实际货物、权限、报酬和违约处罚由宿主协调。详见[完整示例](demo/main.cpp)和[设计约束](docs/design.md)。

## 独立接入

复制模块目录后通过 `add_subdirectory` 加入工程，链接 `gamekit::contract`。也可在仓库根目录运行以下命令。

```sh
cmake -S modules/trade/contract -B build/isolated/contract -DCMAKE_BUILD_TYPE=Release
cmake --build build/isolated/contract --config Release
ctest --test-dir build/isolated/contract -C Release --output-on-failure
build/isolated/contract/contract_demo
build/isolated/contract/contract_benchmark
```

多配置生成器的可执行文件在构建目录的 `Release/` 下。基准运行 100 轮，每轮创建 1,000 份委托，各部分交付一次并重试一次，随后 500 份补齐履约，500 份到期违约。输出每轮耗时的 P50、P95 和 P99，单位为毫秒。
