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

    CHECK(!grid.chunk_bounds({0, 0}) && !grid.sample_layers(0, 0));
    CHECK(!grid.apply({}));
    CHECK(grid.restore({5, 3, std::vector<std::int32_t>(15, 10), {2}}));
    CHECK((grid.chunk_bounds({0, 0}) == Rect{0, 0, 2, 2}));
    CHECK((grid.chunk_bounds({2, 1}) == Rect{4, 2, 1, 1}));
    CHECK(!grid.chunk_bounds({3, 0}) && !grid.chunk_bounds({large, large}));
    CHECK(!grid.sample_layers(0, std::numeric_limits<double>::quiet_NaN()));

    // 横跨三块的隧道保留上方道路，同一批还能再挖一层并调整边角块。
    const Edit tunnel[] = {
        {{1, 0, 4, 2}, Cavity{2, 6}},
        {{2, 0, 2, 2}, Cavity{-6, -1}},
        {*grid.chunk_bounds({2, 1}), 3}
    };
    const ChunkChanges changed{
        {{0, 0}, {1, 0, 1, 2}}, {{1, 0}, {2, 0, 2, 2}},
        {{2, 0}, {4, 0, 1, 2}}, {{2, 1}, {4, 2, 1, 1}}
    };
    CHECK(grid.apply(tunnel) == changed);
    const auto crossing = grid.sample_layers(1.5, 0.5);
    CHECK(crossing && crossing->surface == 10 && grid.sample(1.5, 0.5) == 10);
    CHECK((crossing->cavities == std::vector<Cavity>{{2, 6}}));
    CHECK((grid.sample_layers(2.5, 0.5)->cavities == std::vector<Cavity>{{-6, -1}, {2, 6}}));
    CHECK((grid.sample_layers(4, 1)->cavities == std::vector<Cavity>{{2, 6}}));
    CHECK(grid.sample_layers(0.5, 0)->cavities.empty() && grid.sample(4, 2) == 13);
    CHECK(grid.adjust({0, 0, 4, 1}, -3) && grid.sample_layers(2, 0.5)->surface == 8.5);
    const auto underground = grid.capture();
    CHECK(copy.restore(underground) && copy.capture() == underground);
    CHECK(!grid.adjust({0, 0, 4, 1}, -1));

    // 后续命令看到前一条的临时结果，任意一步失败时，所有块都保留原值。
    for (const auto invalid : {
        Edit{{4, 2, 1, 1}, high}, Edit{{0, 0, 1, 1}, -1},
        Edit{{4, 2, large, 1}, 1}, Edit{{0, 0, 0, 1}, Cavity{1, 2}},
        Edit{{1, 0, 1, 1}, Cavity{6, 7}}, Edit{{1, 1, 1, 1}, Cavity{2, 2}},
        Edit{{1, 1, 1, 1}, Cavity{2, 1}}, Edit{{1, 0, 1, 1}, 0}
    }) {
        const Edit batch[] = {{{4, 2, 1, 1}, 1}, {{0, 0, 1, 1}, Cavity{1, 6}}, invalid};
        CHECK(!grid.apply(batch) && grid.capture() == underground);
    }
    const Edit merge[] = {
        {{2, 0, 1, 1}, Cavity{-1, 2}}, {{1, 0, 2, 1}, Cavity{3, 5}},
        {{4, 2, 1, 1}, -1}, {{4, 2, 1, 1}, 1}
    };
    CHECK((grid.apply(merge) == ChunkChanges{{{1, 0}, {2, 0, 1, 1}}}));
    CHECK((grid.sample_layers(2, 0)->cavities == std::vector<Cavity>{{-6, 6}}));
    CHECK((grid.sample_layers(2.5, 0)->cavities == std::vector<Cavity>{{-6, -1}, {2, 6}}));
    CHECK(grid.apply(merge) == ChunkChanges{});

    const auto merged = grid.capture();
    for (const auto& invalid : {
        TerrainSnapshot{1, 1, {9}, {0}},
        TerrainSnapshot{1, 1, {9}, {1}, {{{1, 0}, {{0, 1}}}}},
        TerrainSnapshot{1, 1, {9}, {1}, {{{0, 0}, {}}}},
        TerrainSnapshot{1, 1, {9}, {1}, {{{0, 0}, {{0, 9}}}}},
        TerrainSnapshot{1, 1, {9}, {1}, {{{0, 0}, {{2, 2}}}}},
        TerrainSnapshot{1, 1, {9}, {1}, {{{0, 0}, {{1, 4}, {3, 6}}}}},
        TerrainSnapshot{1, 1, {9}, {1}, {{{0, 0}, {{1, 4}, {4, 6}}}}},
        TerrainSnapshot{1, 1, {9}, {1}, {{{0, 0}, {{5, 7}, {1, 3}}}}}
    }) CHECK(!grid.restore(invalid) && grid.capture() == merged);

    CHECK(!grid.validate_config({0}) && !grid.apply_config({0}) && grid.capture() == merged);
    CHECK(grid.validate_config({1}) && grid.config().chunk_size == 2);
    auto resized = merged;
    resized.config.chunk_size = 1;
    CHECK(grid.apply_config({1}) && grid.capture() == resized);
    const Edit raise_and_dig[] = {{{0, 1, 1, 2}, 2}, {{0, 1, 1, 2}, Cavity{5, 11}}};
    CHECK((grid.apply(raise_and_dig) == ChunkChanges{
        {{0, 1}, {0, 1, 1, 1}}, {{0, 2}, {0, 2, 1, 1}}
    }));
    CHECK(grid.sample_layers(0, 1.5)->cavities.front().ceiling == 11);
    CHECK(grid.restore({1, 1, {high}, {large}}));
    CHECK((grid.chunk_bounds({0, 0}) == Rect{0, 0, 1, 1}));
    const Edit extreme[] = {{{0, 0, 1, 1}, Cavity{low, high - 1}}};
    CHECK(grid.apply(extreme) && grid.sample_layers(0, 0)->cavities.front().floor == low);
}
