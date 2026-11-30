# v0.1 验证记录

环境：Linux x86_64 容器，AMD EPYC 9V74 80-Core Processor，GCC 14.2.0。使用单线程角色核心；共享环境结果仅供基线参考。

## 已执行

从仓库内容重建本地核心源码，Git Blob SHA 与远程文件一致。

在 `modules/character` 下的等价目录执行：

```bash
g++ -std=c++20 -Wall -Wextra -Wpedantic -O0 -g -Iinclude src/character_manager.cpp tests/character_test.cpp -o core-test
./core-test
g++ -std=c++20 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -Iinclude src/character_manager.cpp tests/character_test.cpp -o core-test-sanitize
./core-test-sanitize
g++ -std=c++20 -O3 -DNDEBUG -Wall -Wextra -Wpedantic -Iinclude src/character_manager.cpp benchmarks/character_benchmark.cpp -o character_benchmark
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

## 待验证

容器没有 yaml-cpp 开发包，且无法联网安装；因此完整 CMake 构建、C++ YAML 加载器测试及控制台 Demo 尚未执行。安装 yaml-cpp 0.7+ 后按 README 运行 CMake/CTest，确认通过后再验收。未测试其他平台或 WASM。
