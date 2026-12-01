# Economy / 经济模块

独立货币、钱包、整数定价、报价及流水；通过 Inventory 公开接口原子交易。支持多个货币定义，每钱包一种货币。无真实货币支付或联网。

- [设计与事务契约](docs/design.md)
- [C API](include/gamekit/economy/economy_api.h)
- [C++ API](include/gamekit/economy/economy_manager.hpp)
- [市场模板](templates/example.yaml)

```bash
./scripts/build.sh all
./build/dev/modules/economy/economy_demo modules/economy/templates/example.yaml
ctest --preset dev -R economy
./scripts/run_web.sh
```

打开 http://localhost:8080/nautilus/ ，靠近家园商店进行交易。生产配方、动态市场和税费留在下一版。
