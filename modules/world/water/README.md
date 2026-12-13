# Water 区域水文

Water 按区域维护蓄水量，依据地形采样和相邻区域的水位差交换水量。宿主提供高程、面积、连通边界和每步的入流与取水请求。每个区域可独立设置向系统外排水的溢流口。模块仅依赖 C++20 标准库。

```cpp
#include <gamekit/water/water.hpp>

bool release_water() {
    using namespace gamekit::water;
    Water river;
    // 两个面积各 10 平方米的区域，闸门起初关闭。
    WaterConfig config{{{2, 10, 5}, {0, 10}}, {{0, 1, 2, true}}};
    if (!river.restore({config, {20, 0}})) return false;
    constexpr Exchange rain[] = {{3, 0}, {}};
    auto stored = river.step(5, rain);
    if (!stored || stored->regions[0].overflow_m3 != 5) return false;

    config.boundaries[0].blocked = false;
    if (!river.apply_config(config)) return false;
    auto released = river.step(2);
    return released && released->flow_m3_s[0] == 2 && river.volume_m3(1) == 4;
}
```

水库底高程为 2 米，溢流口高程为 5 米，可蓄水 30 立方米。关闸时初始 20 立方米加上 15 立方米入流，溢出 5 立方米。开闸后两秒内向下游放水 4 立方米。[完整示例](demo/main.cpp)继续模拟灌溉，宿主只能按返回的 `withdrawn_m3` 供水。

宿主读取 [YAML 示例](templates/example.yaml)并核对版本和标识，将区域、边界映射为 `WaterConfig`，再提供等长的初始水量列表。`config()` 和 `capture()` 返回独立副本。用 `validate_config` 预检调整、`apply_config` 提交。调参保留每个区域的水量，快照恢复同时替换配置与水量。详见[设计说明](docs/design.md)。

## 独立接入

复制本目录到宿主工程，使用 `add_subdirectory(water)` 并链接 `gamekit::water`。从仓库根目录运行以下命令，可独立构建、运行测试和示例，再执行基准。

```sh
python3 tests/standalone/verify.py water
```

`water_benchmark` 在 10,000 个串联区域中交替放入 10 和 0 立方米水，连续模拟 100 步，每步 0.01 秒。输出单步毫秒数的 p50、p95 和 p99。计时不含初始化和每步的守恒校验。
