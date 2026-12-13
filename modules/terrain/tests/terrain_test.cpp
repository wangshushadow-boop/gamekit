#include "gamekit/terrain/terrain.hpp"
#include <iostream>
#include <limits>

using namespace gamekit::terrain;
#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << " " << #expr << '\n'; return 1; } } while (false)

int main() {
    Terrain grid;
    CHECK(!grid.sample(0, 0) && !grid.adjust({0, 0, 1, 1}, 1));
    CHECK(grid.restore({3, 2, {0, 2, 4, 6, 8, 10}}));
    CHECK(grid.sample(0, 0) == 0 && grid.sample(2, 1) == 10);
    CHECK(grid.sample(2, 0.5) == 7 && grid.sample(0.5, 1) == 7);
    CHECK(grid.sample(0.25, 0.5) == 3.5);
    CHECK(!grid.sample(-0.1, 0) && !grid.sample(0, -1));
    CHECK(!grid.sample(2.001, 1) && !grid.sample(2, 1.001));
    CHECK(!grid.sample(std::numeric_limits<double>::quiet_NaN(), 0));
    CHECK(!grid.sample(0, std::numeric_limits<double>::infinity()));

    CHECK(grid.adjust({1, 0, 2, 2}, -4));
    CHECK((grid.capture() == TerrainSnapshot{3, 2, {0, -2, 0, 6, 4, 6}}));
    CHECK(grid.adjust({2, 1, 1, 1}, 2) && grid.adjust({2, 1, 1, 1}, 2));
    CHECK(grid.sample(2, 1) == 10 && grid.sample(1.5, 0.5) == 3);
    const auto saved = grid.capture();
    Terrain copy;
    CHECK(copy.restore(saved) && copy.capture() == saved);
    for (double y = 0; y <= 1; y += 0.25)
        for (double x = 0; x <= 2; x += 0.25)
            CHECK(copy.sample(x, y) == grid.sample(x, y));
    CHECK(copy.adjust({0, 0, 3, 2}, -1) && copy.sample(0, 0) == -1);

    constexpr auto large = std::numeric_limits<std::uint32_t>::max();
    CHECK(!grid.adjust({0, 0, 0, 1}, 1) && !grid.adjust({0, 0, 1, 0}, 1));
    CHECK(!grid.adjust({0, 0, 1, 1}, 0));
    CHECK(!grid.adjust({2, 0, 2, 1}, 1) && !grid.adjust({1, 1, 1, 2}, 1));
    CHECK(!grid.adjust({large, 0, 2, 1}, 1) && !grid.adjust({0, 1, 1, large}, 1));
    CHECK(!grid.restore({0, 1, {}}) && !grid.restore({1, 0, {}}));
    CHECK(!grid.restore({2, 2, {1, 2, 3}}) && !grid.restore({1, 1, {0, 1}}));
    CHECK(!grid.restore({large, large, {1}}));
    CHECK(grid.capture() == saved);

    constexpr auto high = std::numeric_limits<std::int32_t>::max();
    constexpr auto low = std::numeric_limits<std::int32_t>::min();
    const TerrainSnapshot limits{1, 3, {0, high, low}};
    CHECK(grid.restore(limits) && grid.sample(0, 1.5) == -0.5);
    CHECK(!grid.adjust({0, 0, 1, 3}, 1) && !grid.adjust({0, 0, 1, 3}, -1));
    CHECK(grid.capture() == limits);
    CHECK(grid.restore({1, 1, {0}}) && grid.adjust({0, 0, 1, 1}, low));
    CHECK(grid.sample(0, 0) == low && !grid.sample(0.1, 0));
    CHECK(grid.restore({}) && !grid.sample(0, 0));
}
