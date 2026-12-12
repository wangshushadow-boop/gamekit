# 采样任务与奖励

[示例](main.cpp)由宿主协调四个独立模块。Quest 维护接取轮次，Objective 累计两份样本，Reservation 管理单名额工作台，Loot 根据显式随机样本生成奖励清单。它们互不引用。

工作台的第一次预约在第 2 步到期。玩家重新预约后，目标未完成、使用旧凭证或样本不足的提交都应失败。成功提交返回两件固定奖励和一件随机奖励，释放工作台。重复提交无法获得第二份奖励。

示例只返回奖励清单。接入真实背包时，宿主需要在提交前验证容量，并将物品交付、任务状态和预约释放放在同一事务中。

在已配置的根工程运行以下命令。需启用 `GAMEKIT_BUILD_EXAMPLES` 和 `BUILD_TESTING`。

```sh
cmake --build --preset dev --target quest_rewards_demo
ctest --preset dev -R '^examples\.quest_rewards$' --output-on-failure
```
