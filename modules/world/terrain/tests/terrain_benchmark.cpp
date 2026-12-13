#include "gamekit/terrain/terrain.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <iostream>

int main() {
    using namespace gamekit::terrain;
    constexpr std::uint32_t side = 256;
    constexpr std::uint32_t tile = 8;
    Terrain grid;
    const TerrainSnapshot flat{side, side, std::vector<std::int32_t>(side * side)};
    if (!grid.restore(flat)) return 1;

    std::array<double, 100> times{};
    for (auto& ms : times) {
        const auto start = std::chrono::steady_clock::now();
        for (std::uint32_t y = 0; y < side; y += tile) {
            for (std::uint32_t x = 0; x < side; x += tile) {
                const Rect area{x, y, tile, tile};
                if (!grid.adjust(area, -1) || grid.sample(x + 3.5, y + 3.5) != -1 ||
                    !grid.adjust(area, 1)) return 1;
            }
        }
        ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        if (grid.capture() != flat) return 1;
    }
    std::sort(times.begin(), times.end());
    std::cout << "side=" << side << " tile=" << tile << " rounds=" << times.size()
              << " p50_ms=" << times[49] << " p95_ms=" << times[94] << " p99_ms=" << times[98] << '\n';

    // 三个块中的同一段隧道和道路，恢复初始网格与校验结果均不计时。
    constexpr Rect road{24, 8, 48, 8};
    const Edit edits[] = {{road, Cavity{-6, -2}}, {road, 1}};
    for (auto& ms : times) {
        if (!grid.restore(flat)) return 1;
        const auto start = std::chrono::steady_clock::now();
        const auto changes = grid.apply(edits);
        ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        const auto sample = grid.sample_layers(31.5, 10.5);
        if (!changes || changes->size() != 3 || !sample || sample->surface != 1 ||
            sample->cavities != std::vector<Cavity>{{-6, -2}}) return 1;
    }
    std::sort(times.begin(), times.end());
    std::cout << "tunnel_points=" << road.width * road.height << " rounds=" << times.size()
              << " p50_ms=" << times[49] << " p95_ms=" << times[94] << " p99_ms=" << times[98] << '\n';
}
