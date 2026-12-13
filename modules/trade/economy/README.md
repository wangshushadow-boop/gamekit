# Economy / 经济模块

`gamekit::economy` 负责游戏内的货币、钱包、整数定价、市场报价和交易流水。核心仅依赖 C++20 标准库。宿主决定交易权限与时机，实物交付由宿主或[组合层](../../../modules/integration/README.md)完成。

## 最小购买示例

玩家初始有 100 个最小货币单位。购买两件单价为 5 的商品，交付成功后玩家剩余 90，商家收到 10。交付失败时双方余额保持不变。

```cpp
#include "gamekit/economy/economy.hpp"

bool purchase(const gamekit::economy::Delivery& deliver) {
    using namespace gamekit::economy;
    EconomyManager m;
    if (m.register_currency("gold") ||
        m.register_market({1, "market", "gold", {{"bread", 5, 3}}})) return false;

    const auto player = m.create_wallet("gold");
    const auto shop = m.create_wallet("gold");
    if (!player || !shop || m.deposit(1, player.value, 100)) return false;
    const TradeRequest order{2, "market", "bread", ECONOMY_BUY, 2,
                             {player.value, 1}, {shop.value, 2}};
    return m.settle(order, deliver) == ECONOMY_OK;
}
```

示例中的交付引用 1 和 2 由宿主解释。使用 Inventory 时传入真实容器编号。宿主应在同一份账务的生命周期内复用管理器。

## 冻结资金与分批付款

C++ 接口用冻结请求号标识一笔资金。以下各步可分时调用，重试同一步须沿用原请求号。假设付款方初始余额为 100，双方币种相同。

```cpp
gamekit::economy::Error pay_in_parts(gamekit::economy::EconomyManager& m,
                                    gamekit::economy::WalletId payer,
                                    gamekit::economy::WalletId payee) {
    if (auto e = m.freeze(10, payer, 80)) return e;                   // 可用 20，冻结 80
    if (auto e = m.transfer_frozen(11, 10, payer, payee, 30)) return e;
    if (auto e = m.transfer_frozen(12, 10, payer, payee, 10)) return e;
    return m.release(13, 10, payer);                                // 解冻余款 40，可用 60
}
```

`balance(payer)` 返回总额，`available(payer)` 和 `frozen(payer)` 返回可用额和冻结额，`remaining(10)` 返回指定冻结的余款。要同步锁货、交付或解锁，可给每一步传入交付回调和用于核对重试的请求上下文。详见[事务与快照契约](docs/design.md)。

## 独立接入

按[独立构建步骤](../../../tests/standalone/README.md)选择 `-DMODULE=economy`。`economy_demo` 默认使用内置报价，启用 YAML 后可传入[市场模板](templates/example.yaml)。测试和基准源码均在 `tests/`，`economy_benchmark` 单独运行。

| 目标 | 入口 | 独立构建选项 |
| --- | --- | --- |
| `gamekit::economy` | [C++ 接口](include/gamekit/economy/economy.hpp) | 始终启用 |
| `gamekit::economy_yaml` | [市场加载器](include/gamekit/economy/template_loader.hpp) | `GAMEKIT_ECONOMY_YAML=ON`，需要 yaml-cpp 0.7+ |
| `gamekit::economy_api` | [原生 C 接口](include/gamekit/economy/economy_api.h) | `GAMEKIT_ECONOMY_API` 默认开启 |

C 接口可用 `economy_register_market` 直接注册报价。启用 YAML 后可通过 [economy_yaml_api.h](include/gamekit/economy/economy_yaml_api.h) 加载模板。根工程为 Nautilus 默认开启 YAML。
