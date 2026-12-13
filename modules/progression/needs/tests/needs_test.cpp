#include "gamekit/needs/needs.hpp"

#include <iostream>
#include <limits>

using namespace gamekit::needs;
#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << " " << #expr << '\n'; return 1; } } while (false)

int main() {
    constexpr Bounds range{10, 90};
    CHECK(advance(50, range, -3, 4) == 38);
    CHECK(advance(50, range, 3, 4) == 62);
    CHECK(advance(50, range, 3, 0) == 50);
    CHECK(advance(50, range, 0, 10) == 50);
    CHECK(advance(12, {12, 12}, 3, 4) == 12);

    const auto depleted = advance(50, range, -3, 20);
    CHECK(depleted == 10);
    CHECK(advance(*depleted, range, -1, 1) == 10);
    CHECK(advance(*depleted, range, 2, 1) == 12);
    const auto full = advance(50, range, 3, 20);
    CHECK(full == 90);
    CHECK(advance(*full, {10, 95}, 3, 2) == 95);
    CHECK(!advance(*full, {10, 89}, -2, 1));
    CHECK(advance(*full, range, 1, 1) == 90);
    CHECK(advance(*full, range, -2, 1) == 88);

    for (int rate : {-3, -1, 1, 3}) {
        std::int32_t value = 50;
        for (int ticks = 1; ticks <= 50; ++ticks) {
            const auto next = advance(value, range, rate, 1);
            CHECK(next && next == advance(50, range, rate, ticks));
            value = *next;
        }
    }

    CHECK(!advance(50, {90, 10}, 1, 1));
    CHECK(!advance(9, range, 1, 1));
    CHECK(!advance(91, range, -1, 0));
    CHECK(!advance(50, range, 0, -1));

    constexpr auto low = std::numeric_limits<std::int32_t>::min();
    constexpr auto high = std::numeric_limits<std::int32_t>::max();
    CHECK(advance(low, {low, high}, high, high) == high);
    CHECK(advance(high, {low, high}, low, high) == low);
    CHECK(advance(low, {low, high}, high, 2) == high - 1);
}
