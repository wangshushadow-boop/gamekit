# Economy / 经济模块

独立货币、钱包、整数定价、报价及流水；通过同步回调提交交付。支持多个货币定义，每钱包一种货币。无真实货币支付或联网。

用 `capture()` 保存账务，再在注册了相同货币和市场的空管理器中调用 `restore(snapshot, &error)`。恢复不触发实物交付。恢复成功返回 `true`，错误码指针可省略。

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

独立接入见[构建步骤](../../examples/standalone/README.md)，实物交易见[组合层](../../composition/README.md)。
