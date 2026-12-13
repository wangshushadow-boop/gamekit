#include "gamekit/water/water.hpp"

#include <iostream>

int main() {
    using namespace gamekit::water;
    Water river;
    WaterConfig config{{{2, 10, 5}, {0, 10}}, {{0, 1, 2, true}}};
    if (!river.restore({config, {20, 0}})) return 1;

    // 关闸蓄水，库容为 30 立方米，多余的 5 立方米从外部溢流口排出。
    constexpr Exchange rain[] = {{3, 0}, {}};
    const auto stored = river.step(5, rain);
    if (!stored || stored->regions[0].overflow_m3 != 5 || river.volume_m3(1) != 0) return 1;

    config.boundaries[0].blocked = false;
    if (!river.apply_config(config)) return 1;
    const auto released = river.step(2);
    if (!released || released->regions[0].volume_m3 != 26 || released->regions[1].volume_m3 != 4) return 1;

    constexpr Exchange irrigation[] = {{}, {0, 10}};
    const auto delivered = river.step(1, irrigation);
    if (!delivered || delivered->regions[1].withdrawn_m3 != 4) return 1;
    std::cout << "overflow_m3=" << stored->regions[0].overflow_m3
              << " flow_m3_s=" << released->flow_m3_s[0]
              << " irrigation_m3=" << delivered->regions[1].withdrawn_m3 << '\n';
}
