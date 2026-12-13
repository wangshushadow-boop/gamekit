#include "gamekit/loot/loot.hpp"
#include <cmath>
#include <iostream>
#include <limits>

using namespace gamekit::loot;
#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << " " << #expr << '\n'; return 1; } } while (false)

int main() {
    constexpr auto limit = std::numeric_limits<std::uint32_t>::max();
    constexpr double nan = std::numeric_limits<double>::quiet_NaN();
    const double last = std::nextafter(1., 0.);
    Table fixed;
    CHECK(!roll(fixed));
    fixed.guaranteed = {{1}};
    CHECK(!roll(fixed, {}, 0));
    CHECK((roll(fixed, {}, limit) == Drops{{1, limit}}));
    fixed.guaranteed.push_back({1, 2, 2});
    CHECK((roll(fixed, {}, 3) == Drops{{1, 9}}));
    CHECK(!roll(fixed, {}, limit));
    fixed.guaranteed = {{1, limit, limit}, {1}};
    CHECK(!roll(fixed));
    fixed.guaranteed = {{1, 1, limit}};
    CHECK((roll(fixed, {&last, 1}) == Drops{{1, limit}}));

    Table chance;
    chance.independent = {{{1}, .25}, {{2, 1, 3}, 0.}};
    const double miss[] = {.25, 0.};
    CHECK(roll(chance, miss) == Drops{});
    chance.independent.front().probability = .5;
    CHECK((roll(chance, miss) == Drops{{1, 1}}));
    chance.independent.front().probability = .25;
    chance.independent.push_back({{3}, 1.});
    const double hit[] = {std::nextafter(.25, 0.), 0., last};
    CHECK((roll(chance, hit) == Drops{{1, 1}, {3, 1}}));
    for (double invalid : {-1., 1.1, nan, std::numeric_limits<double>::infinity()}) {
        chance.independent.front().probability = invalid;
        CHECK(!roll(chance, hit));
    }
    chance.independent.front().probability = .25;
    CHECK((roll(chance, hit) == Drops{{1, 1}, {3, 1}}));

    Table table;
    table.guaranteed = {{1, 1, 4}};
    table.independent = {{{1, 2, 3}, .5}};
    table.groups = {{{{2}, 1}, {{3, 1, 2}, 3}}, {{{4}, limit}, {{5}, limit}}};
    const double samples[] = {0., 0., .5, std::nextafter(.25, 0.), .5, last, .5, .25, last, 0.};
    const Drops expected{{1, 8}, {2, 1}, {3, 2}, {4, 1}, {5, 1}};
    CHECK(roll(table, samples, 2) == expected);
    CHECK(roll(table, samples, 2) == expected);
    CHECK((roll(table, samples) == Drops{{1, 4}, {2, 1}, {5, 1}}));
    CHECK(!roll(table, std::span{samples}.first(9), 2));
    for (double invalid : {-.1, 1., nan, std::numeric_limits<double>::infinity()}) {
        const double bad[] = {0., .5, .25, invalid, 0.};
        CHECK(!roll(table, bad));
    }

    // 即使该项本轮不会命中，也必须校验配置。
    for (Item invalid : {Item{0}, Item{1, 0, 2}, Item{1, 2, 1}}) {
        table.groups.front().back().item = invalid;
        CHECK(!roll(table, samples));
    }
    table.groups = {{{{1}, 1}, {{2}, 0}}};
    CHECK(!roll(table, samples));
    table.groups = {{}};
    CHECK(!roll(table, samples));
}
