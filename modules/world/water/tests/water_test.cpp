#include "gamekit/water/water.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>

using namespace gamekit::water;
#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << " " << #expr << '\n'; return 1; } } while (false)

int main() {
    Water water;
    CHECK(!water.step(1) && !water.volume_m3(0) && !water.level_m(0));
    const WaterConfig channel{{{0, 1}, {0, 1}}, {{0, 1, 2, false}}};
    CHECK(water.restore({channel, {10, 0}}));
    CHECK(!water.level_m(2) && !water.volume_m3(2));
    auto result = water.step(1);
    CHECK(result && result->regions[0].volume_m3 == 8 && result->regions[1].volume_m3 == 2);
    CHECK(result->flow_m3_s[0] == 2 && result->affected == std::vector<std::size_t>({0, 1}));

    // 同一份快照分别模拟筑坝和继续通水，再开闸应恢复交换。
    const auto saved = water.capture();
    Water copy;
    CHECK(copy.restore(saved) && copy.capture() == saved);
    auto dam = water.config();
    dam.boundaries[0].blocked = true;
    CHECK(water.validate_config(dam) && water.capture() == saved);
    CHECK(water.apply_config(dam) && water.apply_config(dam));
    CHECK(water.volume_m3(0) == 8 && water.level_m(1) == 2);
    CHECK(copy.step(2)->flow_m3_s[0] == 1.5 && copy.level_m(0) == 5 && copy.level_m(1) == 5);
    CHECK(copy.step(2)->affected.empty());
    constexpr Exchange pump[] = {{0, 100}, {2, 0}};
    result = water.step(0.5, pump);
    CHECK(result && result->flow_m3_s[0] == 0 && result->regions[0].withdrawn_m3 == 8);
    CHECK(result->regions[1].inflow_m3 == 1 && water.volume_m3(0) == 0 && water.volume_m3(1) == 3);
    CHECK(water.step(0.5, pump)->regions[0].withdrawn_m3 == 0);
    CHECK(water.apply_config(channel) && water.step(1)->flow_m3_s[0] == -2);
    CHECK(water.volume_m3(0) == 2 && water.volume_m3(1) == 2 && copy.level_m(0) == 5);

    // 不同面积、底高程的两区达到相同水位。抬高干地后不应从干地向低处放水。
    CHECK(water.restore({{{{2, 1}, {-1, 3}}, {{0, 1, 100}}}, {13, 0}}));
    CHECK(water.step(1) && water.level_m(0) == 3 && water.level_m(1) == 3);
    auto terrain = water.config();
    terrain.regions[0].elevation_m = 20;
    CHECK(water.apply_config(terrain) && water.step(1) && water.volume_m3(0) == 0);
    CHECK(water.step(1)->affected.empty() && water.volume_m3(1) == 13);

    // 静态地形蓄水至溢流口。既有水量不因调低出口而丢失。
    CHECK(water.restore({{{{-1, 2, 3}}, {}}, {0}}));
    constexpr Exchange rain[] = {{3, 1}};
    result = water.step(4, rain);
    CHECK(result && result->regions[0].inflow_m3 == 12 && result->regions[0].withdrawn_m3 == 4);
    CHECK(result->regions[0].overflow_m3 == 0 && water.level_m(0) == 3);
    result = water.step(0.5, rain);
    CHECK(result && result->regions[0].overflow_m3 == 1 && water.volume_m3(0) == 8);
    CHECK(result->affected == std::vector<std::size_t>{0});
    auto lowered = water.config();
    lowered.regions[0].spill_level_m = 2;
    CHECK(water.apply_config(lowered) && water.volume_m3(0) == 8);
    CHECK(water.step(1)->regions[0].overflow_m3 == 2 && water.volume_m3(0) == 6);

    // 同时分流，多个出口不能透支。下游下一步才继续传递本步收到的水。
    WaterSnapshot fork{{{{10, 1}, {}, {}, {}, {}},
                        {{0, 1, 50}, {0, 2, 50}, {0, 3, 50}, {3, 4, 50}}}, {3, 0, 0, 0, 0}};
    CHECK(water.restore(fork));
    result = water.step(1);
    CHECK(result && result->affected == std::vector<std::size_t>({0, 1, 2, 3}));
    CHECK(water.capture().volumes_m3 == std::vector<double>({0, 1, 1, 1, 0}));
    std::reverse(fork.config.boundaries.begin(), fork.config.boundaries.end());
    CHECK(copy.restore(fork) && copy.step(1) && copy.capture().volumes_m3 == water.capture().volumes_m3);
    for (int i = 0; i < 1000; ++i) {
        result = water.step(0.1);
        CHECK(result);
        double total = 0;
        for (const auto& region : result->regions) {
            CHECK(region.volume_m3 >= 0 && region.overflow_m3 == 0);
            total += region.volume_m3;
        }
        CHECK(std::abs(total - 3) < 1e-10);
    }

    // 非法配置、输入或运算溢出都不得部分提交。
    CHECK(water.restore(saved));
    const auto rejects = [&](const WaterConfig& config) {
        return !water.validate_config(config) && !water.apply_config(config) &&
               !water.restore({config, saved.volumes_m3}) && water.capture() == saved;
    };
    const auto nan = std::numeric_limits<double>::quiet_NaN();
    const auto inf = std::numeric_limits<double>::infinity();
    const auto large = std::numeric_limits<double>::max();
    CHECK(rejects({{{}, {}, {}}, {}}) && rejects({{{0, 0}, {}}, {}}));
    CHECK(rejects({{{nan, 1}, {}}, {}}) && rejects({{{0, inf}, {}}, {}}));
    CHECK(rejects({{{0, 1, -1}, {}}, {}}) && rejects({{{0, 1, nan}, {}}, {}}));
    CHECK(rejects({{{0, 2, large}, {}}, {}}));
    CHECK(rejects({channel.regions, {{0, 0, 1}}}) && rejects({channel.regions, {{0, 2, 1}}}));
    CHECK(rejects({channel.regions, {{0, 1, 1}, {1, 0, 1}}}));
    CHECK(rejects({channel.regions, {{0, 1, -1}}}) && rejects({channel.regions, {{0, 1, inf}}}));
    CHECK(!water.restore({channel, {1}}) && !water.restore({channel, {-1, 1}}));
    CHECK(!water.restore({channel, {nan, 1}}) && !water.restore({channel, {1, inf}}));
    CHECK(!water.step(0) && !water.step(-1) && !water.step(nan) && !water.step(inf));
    const Exchange invalid[] = {{1, 0}, {0, -1}};
    const Exchange huge[] = {{large, 0}, {}};
    const Exchange tiny_in[] = {{1e-30, 0}, {}};
    const Exchange tiny_out[] = {{0, 1e-30}, {}};
    CHECK(!water.step(1, rain) && !water.step(1, invalid) && !water.step(2, huge));
    CHECK(!water.step(1, tiny_in) && !water.step(1, tiny_out));
    CHECK(!water.step(large) && water.capture() == saved);
    CHECK(water.restore({channel, {1e30, 0}}));
    result = water.step(1);
    CHECK(result && result->affected.empty() && water.volume_m3(1) == 0);
    CHECK(water.restore(saved));
    CHECK(water.capture() == saved && water.restore({}) && !water.step(1));
}
