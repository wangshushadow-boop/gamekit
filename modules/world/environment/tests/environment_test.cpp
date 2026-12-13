#include "gamekit/environment/environment.hpp"
#include <iostream>
#include <limits>

using namespace gamekit::environment;
#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << " " << #expr << '\n'; return 1; } } while (false)

int main() {
    constexpr SafeRange range{0, 30};
    constexpr Interval safe[]{{0, 1}, {15, 2}, {30, 3}, {-5, 0}, {35, 0}};
    CHECK(calculate_exposure(range, {}) == Exposure{});
    CHECK(calculate_exposure(range, safe) == Exposure{});

    constexpr Interval changes[]{{-5, 2}, {20, 4}, {34, 0.5}, {-2, 1}};
    constexpr Interval split[]{{-5, 1}, {-5, 1}, {20, 4}, {34, 0.5}, {-2, 1}};
    constexpr Exposure expected{12, 2};
    CHECK(calculate_exposure(range, changes) == expected);
    CHECK(calculate_exposure(range, split) == expected);
    CHECK((calculate_exposure({-2, -2}, changes) == Exposure{6, 106}));
    CHECK(calculate_exposure(range, changes) == expected);

    constexpr double nan = std::numeric_limits<double>::quiet_NaN();
    constexpr double inf = std::numeric_limits<double>::infinity();
    constexpr double limit = std::numeric_limits<double>::max();
    CHECK(!calculate_exposure({30, 0}, {}));
    CHECK(!calculate_exposure({nan, 30}, safe));
    CHECK(!calculate_exposure({0, inf}, safe));
    constexpr Interval negative[]{{-1, 1}, {20, -1}};
    constexpr Interval invalid_value[]{{nan, 0}};
    constexpr Interval invalid_duration[]{{10, inf}};
    CHECK(!calculate_exposure(range, negative));
    CHECK(!calculate_exposure(range, invalid_value));
    CHECK(!calculate_exposure(range, invalid_duration));

    constexpr Interval zero[]{{limit, 0}};
    constexpr Interval product[]{{-limit, 2}};
    constexpr Interval sum[]{{limit, 1}, {limit, 1}};
    CHECK(calculate_exposure({-limit, -limit}, zero) == Exposure{});
    CHECK(!calculate_exposure(range, product));
    CHECK(!calculate_exposure(range, sum));
}
