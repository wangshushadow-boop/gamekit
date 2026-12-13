# v0.1 历史验证记录

以下记录对应早期固定属性版本。当前命名属性版本见[组合层验收](../../../../modules/integration/README.md)。

环境：Linux x86_64 容器，AMD EPYC 9V74 80-Core Processor，GCC 14.2.0。使用单线程角色核心；共享环境结果仅供基线参考。

## 已执行

从仓库内容重建本地核心源码，Git Blob SHA 与远程文件一致。

以下等价命令按当前源码目录列出。上面的历史结论仅适用于原版本。

```bash
g++ -std=c++20 -Wall -Wextra -Wpedantic -O0 -g -Iinclude src/attributes.cpp src/modifiers.cpp src/resources.cpp src/character_manager.cpp tests/character_test.cpp -o core-test
./core-test
g++ -std=c++20 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -Iinclude src/attributes.cpp src/modifiers.cpp src/resources.cpp src/character_manager.cpp tests/character_test.cpp -o core-test-sanitize
./core-test-sanitize
g++ -std=c++20 -O3 -DNDEBUG -Wall -Wextra -Wpedantic -Iinclude src/attributes.cpp src/modifiers.cpp src/resources.cpp src/character_manager.cpp tests/character_benchmark.cpp -o character_benchmark
/usr/bin/time -v ./character_benchmark
```

核心功能测试通过，ASan/UBSan 未报告问题。两份 YAML 示例使用 PyYAML 验证语法与字段集合通过（文件 SHA 与远程一致）；这不等同于 C++ YAML 加载器测试。

## 性能基线

每规模 30 次采样，毫秒，p50 / p95 / p99（按实际样本取最近秩）。读取包含构造值快照，更新为遍历 ID 调用生命值更新。未包含 YAML、AI、物理、战斗、渲染或网络。

| 角色数 | 批量创建 | 批量读取 | 生命更新 | 销毁 |
| ---: | --- | --- | --- | --- |
| 100 | 0.004016 / 0.004717 / 0.009675 | 0.003625 / 0.005008 / 0.010616 | 0.001282 / 0.001332 / 0.001332 | 0.001903 / 0.002003 / 0.002153 |
| 1,000 | 0.031998 / 0.050326 / 0.067322 | 0.037096 / 0.070537 / 0.102074 | 0.012529 / 0.013019 / 0.013060 | 0.018749 / 0.018898 / 0.019069 |
| 10,000 | 0.341826 / 0.546585 / 0.676251 | 0.385111 / 0.805386 / 0.991817 | 0.125870 / 0.183107 / 0.276117 | 0.191148 / 0.278931 / 0.313153 |

整个基准进程峰值 RSS：5,496 KiB，包含程序/运行库及各规模采样，不能据此直接计算单角色内存。没有证据表明当前核心需要 ECS 或多线程。

## 跨语言集成验证（2026-11-30）

[GitHub Actions 运行](https://github.com/wangshushadow-boop/gamekit/actions/runs/46394465705)，提交 `3db96bb85204`，Ubuntu 24.04、Emscripten 4.0.15、Three.js 0.170.0、Playwright 1.51.1 Chromium。构建及测试全部成功。

| 测试 | 结果 |
| --- | --- |
| 原生 CMake/CTest | 4/4 通过：character.c_api、character.core、character.yaml、character.demo |
| Node WASM smoke | 100 / 1000 / 10000 角色均通过 |
| Chromium WebGL smoke | 100 / 1000 / 10000 角色均通过 |
| gamekit-web 构建产物 | 上传成功（1,727,796 字节） |

WASM 测试覆盖真实 uint64_t ID、生命值、死亡、属性修正、位姿、销毁后的无效 ID；浏览器测试验证页面加载、交互及批量读取。该结果不是实际游戏 FPS 或性能承诺，前面的性能表仍为原生核心基线，不等同于 WASM 测量。

[下载已测试的网页产物](https://github.com/wangshushadow-boop/gamekit/actions/runs/46394465705/artifacts/15365514051)。产物可能按 GitHub 保留策略过期，可从后续成功的 CI 下载新版本。当前 Pages 部署未运行，Windows/macOS、Unity、Unreal、Godot 及真实设备 GPU 尚未验证。用户已确认本地测试成功（未提供机器配置和具体日志，不补写未经核实的数据）。验收代码基线：`7daa6558a16e8705c08e0f14171f4902ced72d74`；正式 Git Tag 待创建。
