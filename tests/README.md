# 仓库级验证

| 目录 | 验证内容 |
| --- | --- |
| [standalone](standalone/README.md) | 在空白工程中逐个编译基础模块，运行测试、示例和基准 |
| [integration](integration/) | 通过公开接口验证换装、交易的成功与回滚，以及[采样任务和奖励](integration/quest_rewards/README.md)的重复提交 |
| [stress](stress/) | 测量换装与交易耗时，验证反复操作后的物品与货币守恒 |

模块自身的单元测试保留在模块目录，具体玩法由 [Nautilus 测试](../games/nautilus/tests/)验证。网页示例和 WASM 的验证脚本位于 [Three.js 测试目录](../engines/threejs/tests/)。

[历史验证记录](module-verification.md)保留了各次本地测试的环境、命令、结果和未覆盖项。

## 运行

在仓库根目录执行。原生测试使用 `BUILD_TESTING=ON`，网页示例由 `GAMEKIT_BUILD_EXAMPLES` 控制。

```sh
python3 tests/standalone/verify.py movement spatial
cmake --preset dev
cmake --build --preset dev
ctest --preset dev -R '^(integration|stress)\.' --output-on-failure
```

单独运行基准时使用 Release 构建。以下路径适用于单配置生成器。

```sh
cmake --preset release
cmake --build --preset release --target loadout_benchmark trade_benchmark assets_stress escrow_stress
build/release/tests/stress/loadout_benchmark
build/release/tests/stress/trade_benchmark
build/release/tests/stress/assets_stress 10000 10
build/release/tests/stress/escrow_stress
```

`escrow_stress` 让一万笔订单共享钱包和一堆货物，分批交割后恢复快照，逆序重试、完成或撤销余单，核对流水、余额、可用库存和残留锁定量。

关闭 `BUILD_TESTING` 时根工程跳过本目录。游戏使用的[换装和交易库](../modules/integration/README.md)由根工程直接装配。
