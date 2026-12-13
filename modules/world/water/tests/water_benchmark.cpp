#include "gamekit/water/water.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <iostream>
#include <utility>

int main() {
    using namespace gamekit::water;
    constexpr std::size_t count = 10000;
    WaterSnapshot channel;
    channel.config.regions.resize(count);
    for (std::size_t i = 0; i < count; ++i) {
        channel.volumes_m3.push_back(i % 2 == 0 ? 10 : 0);
        if (i > 0) channel.config.boundaries.push_back({i - 1, i, 1});
    }
    Water river;
    if (!river.restore(std::move(channel))) return 1;
    std::array<double, 100> times{};
    for (auto& ms : times) {
        const auto start = std::chrono::steady_clock::now();
        const auto result = river.step(0.01);
        ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        if (!result || result->affected.size() != count) return 1;
        double total = 0;
        for (const auto& region : result->regions) total += region.volume_m3;
        if (std::abs(total - count * 5) > 1e-6) return 1;
    }
    std::sort(times.begin(), times.end());
    std::cout << "regions=" << count << " steps=" << times.size()
              << " p50_ms=" << times[49] << " p95_ms=" << times[94] << " p99_ms=" << times[98] << '\n';
}
