# 场景调度和 WebRTC 压测

## 复测

按[联机说明](lan.md)准备 Linux 服务端依赖和测试客户端依赖。首次构建时将已安装的依赖目录放入 CMAKE_PREFIX_PATH。在仓库根目录执行下列命令。

```bash
cmake -S . -B build/pressure -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_CXX_FLAGS_RELEASE="-O2 -DNDEBUG" -DGAMEKIT_BUILD_PHYSICS=ON -DBUILD_TESTING=ON
cmake --build build/pressure --target nautilus_scene_stress nautilus_server -j4
D=build/pressure/games/nautilus
"$D/nautilus_scene_stress" "$D/data" 64 16 1500 8 0 1
"$D/nautilus_scene_stress" "$D/data" 64 16 750 8 0 0
"$D/nautilus_scene_stress" "$D/data" 64 16 750 8 100 0
# 按联机说明生成 B 目录中的 poses.txt 后执行
python3 games/nautilus/tests/rtc_stress.py "$D/nautilus_server" "$D/data" "$B/poses.txt"
```

WebRTC 压测启动 8 个独立客户端进程，每个进程连接 8 个不同账号。全部完成登录和旅行后同时发送输入，随后同步发起旅行、迟到资产请求、正常提交和重复提交。各进程核对回执和快捷栏状态后再断开。客户端沿用同一协议和超时，避免单个 Python 事件循环承担全部解包和确认。

原生测试参数依次是数据目录、场景数、每场景玩家数、计划调度次数、工作线程数、首个场景每步延迟毫秒数、是否启用 Jolt。延迟由替代运动回调注入，不能与 Jolt 同开。CTest 的 nautilus.scene_density 以两个场景各 16 名玩家、150 次调度复现密集碰撞查询，覆盖临时碰撞体反复增删曾引起的 Jolt 崩溃。

## 2026-12-12 跨实例事务复测

使用下方分流测试相同的 Linux 环境、构建参数和命令。WebRTC 用例先确认 64 个账号分布于四类空间的 8 个实例，再同时发起旅行并在同一可靠通道紧接着发送旧地址的快捷栏交换请求。服务端逐人保存完整结构时，首轮超过 15 秒的回执时限。改为同轮合并检查点后，原时限下 64 人全部收到过期拒绝，原流水保持不变。随后用该流水绑定实际装备，再用下一流水提交并重放快捷栏交换，64 个账号的装备均只交换一次，断线 0 次。

原生压力测试用 8 个工作线程运行 64 条线、1,024 名模拟玩家和 5,440 个 NPC。启用 Jolt 的 30 秒测试完成 95,327 / 96,000 个实例步，核对 1,525,232 条移动确认，P99 为 18.20 ms。关闭 Jolt 并注入单实例 100 ms 延迟时，其他实例在 15 秒内完成 47,060 / 47,250 步。该用例验证调度和移动确认，不包含网络事务负载。

## 2026-12-12 实例分流复测

Linux x86_64，Xeon Platinum 8573C，9 个可用逻辑处理器，Jolt 5.3。使用上面的构建和测试命令，构建目录为 `build/verify`，Release 选项为 `-O1 -DNDEBUG`。测试通过 GameHost 的正式路由选择同一公共星球的地表实例，断言 1,024 个模拟玩家均分到 64 条线，每线 16 人。共计 6,464 个角色，8 个工作线程。

| 工况 | 健康实例完成步数 / 计划步数 | 最少完成步数 | P95 | P99 | 最大耗时 | 已核对移动确认数 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Jolt，30 秒 | 94,528 / 96,000 | 1,471 | 15.80 ms | 21.01 ms | 63.21 ms | 1,512,448 |
| 关闭 Jolt，单实例每步延迟 100 ms，15 秒 | 47,249 / 47,250 | 749 | 7.06 ms | 8.38 ms | 19.27 ms | 757,984 |

每个完成步的输入确认均已核对。启用 Jolt 后仍有调度跳步，未稳定达到 50 Hz。延迟组的慢实例执行 125 步，确认数包含该实例，健康实例步数不含该实例。

独立 WebRTC 测试使用 Godot 导出的姿态表，64 个账号同时驻留 8 个实例，覆盖地表、太空、室内和副本，每个实例 8 人。64 个账号均收到至少一次移动确认，最少推进 104 步，测试期间断线 0 次。千人测试只测原生模拟与调度，不代表千人网络并发能力。

## 2026-12-12 分流改造前的单机基线

Linux x86_64，Intel Xeon Platinum 8573C，可用 9 个逻辑处理器、约 9.7 GiB 内存，GCC 14.2，Release，Jolt 5.3。每组在 64 个场景放入 1,024 个模拟玩家和 5,440 个 NPC。每 20 ms 尝试派发一次，场景忙时跳过。各玩家每个已调度步提交一条移动输入。每次回收核对场景步号和所有玩家的移动确认序号，结束时等待在途任务完成。

| 工况 | 健康场景完成步数 / 计划步数 | 完成率 | 最少完成步数 | P95 | P99 | 最大耗时 | 全部移动确认数 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Jolt，30 秒 | 95,615 / 96,000 | 99.60% | 1,489 | 15.36 ms | 17.05 ms | 106.71 ms | 1,529,840 |
| 关闭 Jolt，15 秒 | 48,000 / 48,000 | 100% | 750 | 4.52 ms | 5.60 ms | 17.15 ms | 768,000 |
| 关闭 Jolt，单场景每步延迟 100 ms，15 秒 | 47,126 / 47,250 | 99.74% | 747 | 5.00 ms | 6.03 ms | 33.05 ms | 756,016 |

耗时从准备该场景输入算至宿主回收，含排队和约 0.5 ms 的轮询间隔。延迟组的完成率及耗时仅统计其余 63 个场景，移动确认数包含慢场景的 125 步。Jolt 组峰值常驻内存为 186,984 KiB，跳过 385 个场景步。所有已提交输入都收到了对应确认。该测试只测 GameHost 的模拟和调度，未包含网络及 SQLite 开销，不能据此承诺千人联机持续 50 Hz。

独立联机测试使用回环网络、实际服务端、SQLite 和 aiortc，64 个独立账号分布于 8 个场景。每个客户端以约 100 ms 为间隔发出 20 次不可靠移动输入。64 个客户端都至少收到一次对应移动确认，测试期间零断线，最少推进 44 步。客户端同时退出后服务端在 5 秒内正常停机。此项验证当前连接上限和各客户端的进展，不统计逐包送达率。本次使用固定测试姿态表启动服务端，未运行 Godot 渲染、动画命中或公网弱网测试。

## 相关回归

```bash
cmake --build build/pressure -j4
ctest --test-dir build/pressure -R '^inventory\.|^nautilus\.(scene_.*|universe|planet_motion|motion_prediction|motion_collision|local_players|planet_physics|jolt_platform)$' --output-on-failure -j2
cmake --preset dev
cmake --build --preset dev
ctest --preset dev --output-on-failure
```

本次 Release 专项测试通过 16/16。开发配置通过 48/51，原有的 nautilus.shared_combat、nautilus.actions 和 nautilus.combat_feedback 在改动前后均失败。另以测试姿态表运行 mixed_transport、many_players、shared、live_tuning，四项均通过。
