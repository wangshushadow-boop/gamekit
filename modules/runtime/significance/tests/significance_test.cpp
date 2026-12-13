#include "gamekit/significance/significance.hpp"
#include <iostream>
#include <limits>
#include <stdexcept>

#define CHECK(x) do { if (!(x)) { std::cerr << __LINE__ << ": " #x "\n"; return 1; } } while (false)

namespace {
using namespace gamekit::significance;

bool rejected(double near_distance, double far_distance, double hysteresis, double radius = 0) {
    try {
        (void)DistanceBands(near_distance, far_distance, hysteresis, radius);
    } catch (const std::invalid_argument&) {
        return true;
    }
    return false;
}
}

int main() {
    constexpr double infinity = std::numeric_limits<double>::infinity();
    constexpr double nan = std::numeric_limits<double>::quiet_NaN();
    constexpr double largest = std::numeric_limits<double>::max();
    CHECK(rejected(0, 20, 2));
    CHECK(rejected(10, 12, 2));
    CHECK(rejected(10, 20, -1));
    CHECK(rejected(10, 20, 1, -1));
    CHECK(rejected(nan, 20, 1));
    CHECK(rejected(10, infinity, 1));
    CHECK(rejected(10, 20, nan));
    CHECK(rejected(10, 20, 1, infinity));
    CHECK(rejected(1, largest, largest / 2));

    const DistanceBands bands(10, 20, 2);
    CHECK(bands.query_radius() == 22);
    ObserverDistances first, second;
    CHECK(bands.classify(first.nearest(), Level::full) == Level::minimal);
    CHECK(bands.classify(first.nearest(), Level::minimal, true) == Level::full);
    first.observe(50);
    first.observe(8);
    first.observe(18);
    first.observe(-1);
    first.observe(nan);
    first.observe(infinity);
    CHECK(first.nearest() == 8);
    CHECK(second.nearest() == infinity);
    second.observe(18);
    second.observe(8);
    second.observe(50);
    CHECK(first.nearest() == second.nearest());
    CHECK(bands.classify(first.nearest(), Level::minimal) == Level::full);
    first = {};
    first.observe(0);
    CHECK(first.nearest() == 0);
    CHECK(second.nearest() == 8);

    // 走远与靠近经过相同距离，只有越过各自的边界才切档。
    CHECK(bands.classify(12, Level::full) == Level::full);
    CHECK(bands.classify(12.1, Level::full) == Level::reduced);
    CHECK(bands.classify(12, Level::reduced) == Level::reduced);
    CHECK(bands.classify(10, Level::reduced) == Level::full);
    CHECK(bands.classify(22, Level::reduced) == Level::reduced);
    CHECK(bands.classify(22.1, Level::reduced) == Level::minimal);
    CHECK(bands.classify(22, Level::minimal) == Level::minimal);
    CHECK(bands.classify(20, Level::minimal) == Level::reduced);
    CHECK(bands.classify(22, Level::full) == Level::reduced);
    CHECK(bands.classify(50, Level::full) == Level::minimal);
    CHECK(bands.classify(50, Level::minimal, true) == Level::full);
    CHECK(bands.classify(-1, Level::full) == Level::minimal);
    CHECK(bands.classify(nan, Level::full) == Level::minimal);

    DistanceBands expanded(10, 20, 2, 30);
    CHECK(expanded.query_radius() == 34);
    CHECK(expanded.classify(30, Level::minimal) == Level::full);
    CHECK(expanded.classify(32, Level::full) == Level::full);
    CHECK(expanded.classify(32, Level::minimal) == Level::reduced);
    CHECK(expanded.classify(34, Level::reduced) == Level::reduced);
    CHECK(bands.classify(30, Level::minimal) == Level::minimal);

    // 取消保护后恢复原始近界和远界，并按新迟滞重新计算退出距离。
    auto next = expanded.config();
    next.protected_radius = 0;
    next.hysteresis = 3;
    CHECK(expanded.validate_config(next));
    CHECK(expanded.query_radius() == 34);
    CHECK(expanded.apply_config(next));
    CHECK(expanded.config() == next);
    CHECK(expanded.query_radius() == 23);
    CHECK(expanded.classify(13, Level::full) == Level::full);
    CHECK(expanded.classify(13, Level::minimal) == Level::reduced);
    CHECK(expanded.classify(21, Level::minimal) == Level::minimal);
    CHECK(!expanded.validate_config({10, 13, 3}));
    CHECK(!expanded.apply_config({10, 13, 3}));
    CHECK(!expanded.apply_config({1, largest, largest / 2}));
    CHECK(expanded.config() == next);
    CHECK(expanded.query_radius() == 23);
    CHECK(expanded.classify(13, Level::full) == Level::full);

    const DistanceBands fixed(10, 20, 0, 5);
    CHECK(fixed.classify(10.1, Level::full) == Level::reduced);
    CHECK(fixed.classify(20.1, Level::reduced) == Level::minimal);

    UpdateRates rates{60, 15, 5};
    CHECK(rates.recommended_hz(Level::full) == 60);
    CHECK(rates.recommended_hz(Level::reduced) == 15);
    CHECK(rates.recommended_hz(Level::minimal) == 5);
    rates.reduced_hz = 10;
    CHECK(rates.recommended_hz(Level::reduced) == 10);
    CHECK(UpdateRates{}.recommended_hz(Level::minimal) == 0);
}
