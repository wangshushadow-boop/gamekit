# 可选的游戏组合层

[换装](loadouts/include/gamekit/composition/loadouts.hpp)与[交易](trade/include/gamekit/composition/trade.hpp)是两个可选运行时库。两者保留 `gamekit/composition/` 公开头文件路径和 C++ 命名空间。关闭 `BUILD_TESTING` 后仍可链接。需要联动时，宿主持有管理器并保证串行写入。模块不访问其他模块的存储。新项目可替换组合层和模板。

| 目标 | 责任 | 失败处理 |
| --- | --- | --- |
| `gamekit::loadouts` | 把装备实例、保留容器和按来源标识的属性修正一起更新 | 先预留占用并准备容器副本，属性拒绝时撤销预留 |
| `gamekit::trade` | 将报价和钱包结算与实际物品交付组合 | 库存不足或容量不足时撤销请求，余额和流水不变 |
| `gamekit_loadout_api`、`gamekit_trade_api` | 为跨语言集成提供组合后的操作 | 错误码由调用者检查，释放前先卸下并解绑 |

`gamekit::composition::trade` 接收经济管理器、库存管理器和 `TradeRequest`。双方的交付引用分别填入玩家背包和商店库存的容器编号。交付被拒绝时可以沿用同一请求编号尝试其他背包。成交后重复提交相同请求不会重复扣款或交付。

C++ 的 `Loadouts` 需要先调用 `configure` 提供有序槽位，保留容器容量与布局一致。`get_loadout` 返回只读槽位视图，借用截至下一次写入。Nautilus 从 `templates/equipment/slots.yaml` 读取布局并校验游戏协议。示例 C 接口和 WASM 面板仍使用七槽、72 字节的快照。

[集成测试](../../tests/integration/)验证 C++ 与 C 接口的成功和回滚路径。[跨模块基准](../../tests/stress/)测量换装、交易和资产守恒。

## 复现

单模块的编译、测试与基准见[独立工程](../../tests/standalone/README.md)。根工程使用本地 yaml-cpp、Jolt 和网络依赖。以下命令在 Linux、GCC 14.2、Xeon Platinum 8573C 上验证，场景统计不含迁移阶段。

```sh
cmake -S . -B build/verify -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_CXX_FLAGS_RELEASE="-O1 -DNDEBUG" -DGAMEKIT_BUILD_PHYSICS=ON
cmake --build build/verify -j6
ctest --test-dir build/verify -j3 --output-on-failure
build/verify/tests/stress/loadout_benchmark
build/verify/tests/stress/trade_benchmark
build/verify/tests/stress/assets_stress 10000 10
D=build/verify/games/nautilus
"$D/nautilus_scene_stress" "$D/data" 64 16 1500 8 0 1
python3 games/nautilus/tests/rtc_stress.py "$D/nautilus_server" "$D/data" "$POSE_FIXTURE"
```

最后一项需安装 aiortc，并将 POSE_FIXTURE 指向已准备的姿态数据。使用固定姿态数据验证服务端和协议，不覆盖客户端画面。

## 历史测量结果

- 4 个独立工程各 4 项测试通过。根工程 69 项通过，包含同一批模块测试。
- 10,000 角色各执行 10 轮交易和换装。验证 210,000 条流水、100,000 次重复请求、200,000 次预期拒绝。恢复后核对余额、物品实例和角色等级。
- 独立装备基准完成 100,000 个主体的 3,000,000 次变更。组合基准每批 10,000 个角色的穿戴、替换、卸下和读取耗时中位数为 22.19 ms，每批 10,000 次实物交易为 6.08 ms，均为 30 个样本。
- 64 场景、1,024 名模拟玩家、6,464 个角色、8 个工作线程，30.01 秒完成 77,909 / 96,000 个计划场景步。平均每场景 40.6 Hz，未达到 50 Hz。场景耗时 P95 为 24.05 ms，P99 为 27.59 ms。验证 1,246,544 次输入确认和 2,048 次迁移。
- 另一次测试使用 64 个 WebRTC 客户端，8 个实例全部完成输入确认和资产往返，零断连。

本轮未运行浏览器和 Godot 图形客户端。以上数据仅代表当前测试环境。
