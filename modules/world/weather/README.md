# Weather 天气与昼夜

给定气候规则、种子和时钟频率，`WeatherSchedule` 生成可重复采样的天气周期。调用 `at(tick)` 直接获得类型、气温、风速、相对湿度、剩余秒数、昼夜进度和季节湿润度。多个地区可以共用同一个模拟时钟，分别持有独立的天气周期。

```cpp
#include "gamekit/weather/weather.hpp"

gamekit::weather::WeatherFrame sample() {
    using namespace gamekit::weather;
    constexpr WeatherRule rules[] = {
        // 类型、权重、最短秒数、最长秒数、风速、湿度、是否偏旱季
        {10, 3, 30, 60, 1, .4, true},
        {20, 2, 10, 30, 5, .9, false}
    };
    const WeatherSchedule schedule({180, 10, 28, rules}, 43, 50);
    return schedule.at(1500); // 50 Hz 下的第 30 秒
}
```

持续查询时复用同一个实例。种子、天气类型编号、规则顺序、时钟推进及玩法效果由宿主决定。见[示例](demo/main.cpp)与[设计约束](docs/design.md)。

## 独立接入

仅需 C++20 标准库。将本目录复制到宿主工程，通过 `add_subdirectory` 加入并链接 `gamekit::weather`。在仓库根目录可运行下列命令。

```sh
cmake -S examples/standalone -B build/isolated/weather -DMODULE=weather -DCMAKE_BUILD_TYPE=Release
cmake --build build/isolated/weather --config Release
ctest --test-dir build/isolated/weather -C Release --output-on-failure
build/isolated/weather/weather/weather_benchmark
```

多配置生成器的可执行文件在 `weather/Release/` 下。基准每次前进 137 步，采样同一实例一百万次，输出耗时、雨天次数和平均气温。构造周期的时间不计入采样耗时。
