# Growth 生长与再生

宿主只需为每个对象保存一个剩余秒数，零表示成熟。相同规则的对象可共用一个 `Cycle`。没有中间阶段时，直接用 `Cycle(30)` 表示 30 秒后可再次采集。模块仅依赖 C++20 标准库。

```cpp
#include "gamekit/growth/growth.hpp"

void example() {
    using namespace gamekit::growth;
    constexpr double starts[] = {4, 10};
    const Cycle crop(12, starts);  // 4 秒出芽，10 秒开花，12 秒成熟
    double remaining_s = crop.duration_s();
    constexpr Interval offline[] = {{4}, {60, 0}, {3, 2}};
    remaining_s = advance_segments(remaining_s, offline); // 剩 2 秒
    const auto state = crop.progress(remaining_s);       // 阶段 2，进度 10/12
    remaining_s = advance(remaining_s, {2});             // 再过 2 秒成熟
    if (auto next = crop.after_harvest(remaining_s, 1)) {
        // 假定发放成功，从阶段 1 再生。发放失败则保留原值。
        remaining_s = *next;                            // 剩 8 秒
    }
}
```

时间以秒为单位，倍率默认为 1，零表示暂停。宿主在环境变化时切分时间段，传入 `advance_segments` 或逐段调用 `advance`。每次只推进到成熟，不自动采集。读档前用 `crop.valid(remaining_s)` 检查剩余时间是否在当前周期内。阶段编号、浮点边界和异常约定见[设计说明](docs/design.md)。完整示例见 [demo/main.cpp](demo/main.cpp)。

## 构建与验证

将本目录复制到工程中，使用 `add_subdirectory(growth)`，目标链接 `gamekit::growth`。在仓库根目录可运行以下命令。

```sh
cmake -S examples/standalone -B build/isolated/growth -DMODULE=growth -DCMAKE_BUILD_TYPE=Release
cmake --build build/isolated/growth --config Release
ctest --test-dir build/isolated/growth -C Release --output-on-failure
build/isolated/growth/growth/growth_benchmark
```

多配置生成器的可执行文件位于 `growth/Release/` 子目录。基准用 10,000 个对象执行 100 轮，每轮推进四段环境时间、查询阶段，成熟时立即采集再生。计时不含初始化，输出采集次数、阶段编号总和与耗时。
