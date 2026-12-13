#include "gamekit/logistics/logistics.hpp"
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace gamekit::logistics;
#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << " " << #expr << '\n'; return 1; } } while (false)

int main() {
    try {
        DeliverySchedule invalid(0);
        return 1;
    } catch (const std::invalid_argument&) {}

    DeliverySchedule fleet(10);
    CHECK(!fleet.schedule({0, 2, 1, 5}) && !fleet.schedule({1, 0, 1, 5}));
    CHECK(!fleet.schedule({2, 2, 1, 5}) && !fleet.schedule({1, 2, 0, 5}));
    CHECK(!fleet.schedule({1, 2, 11, 5}) && fleet.available() == 10);
    const Delivery first{1, 2, 6, 5};
    DeliverySchedule adjustable(10);
    CHECK(!adjustable.validate_config({0}) && !adjustable.apply_config({0}));
    CHECK(adjustable.config().capacity == 10 && adjustable.available() == 10);
    CHECK(adjustable.schedule(first) == 1 && adjustable.schedule({2, 3, 2, 6}) == 2);
    const auto underway = adjustable.capture();
    CHECK(!adjustable.validate_config({7}) && !adjustable.apply_config({7}));
    CHECK(adjustable.validate_config({8}) && adjustable.capture() == underway && adjustable.available() == 2);
    CHECK(adjustable.apply_config({8}) && adjustable.available() == 0);
    CHECK(!adjustable.schedule({1, 2, 1, 5}) && !adjustable.restore(underway));
    CHECK(adjustable.apply_config({14}) && adjustable.schedule(first) == 3);
    CHECK(adjustable.arrive(1, 5) == first && adjustable.cancel(2) && adjustable.available() == 8);
    CHECK(adjustable.arrive(3, 5) == first && adjustable.available() == 14);

    CHECK(fleet.schedule(first) == 1 && fleet.find(1) == first);
    CHECK(fleet.available() == 4 && !fleet.schedule({1, 3, 5, 3}));
    CHECK(fleet.schedule({1, 3, 4, 3}) == 2 && fleet.available() == 0);
    const auto full = fleet.capture();
    CHECK(!fleet.arrive(1, 4) && !fleet.cancel(3) && !fleet.arrive(3, 8));
    CHECK(!fleet.schedule({1, 3, 1, 0}) && fleet.capture() == full && fleet.available() == 0);
    CHECK(fleet.cancel(2) && !fleet.cancel(2) && !fleet.arrive(2, 3));
    CHECK(fleet.available() == 4 && fleet.schedule({2, 3, 4, 0}) == 3);
    CHECK(fleet.arrive(3, 0) && fleet.arrive(1, 5) == first);
    CHECK(!fleet.find(1) && !fleet.arrive(1, 6) && !fleet.cancel(1) && fleet.available() == 10);

    DeliverySchedule other(10);
    CHECK(other.restore(full) && other.capture() == full && other.available() == 0);
    CHECK(other.arrive(1, 6) == first && other.available() == 6);
    CHECK(!other.arrive(1, 6) && fleet.available() == 10);
    CHECK(other.restore(fleet.capture()) && !other.arrive(1, 7) && other.available() == 10);
    CHECK(fleet.restore(full) && fleet.cancel(2) && fleet.schedule({2, 3, 4, 0}) == 4);
    CHECK(!fleet.arrive(3, 9) && fleet.available() == 0);

    CHECK(other.schedule(first) == 4);
    const auto saved = other.capture();
    const auto rejects = [&](ScheduleSnapshot invalid) {
        return !other.restore(invalid) && other.capture() == saved && other.available() == 4;
    };
    CHECK(rejects({11, 0, {}}));
    CHECK(rejects({10, 1, {{0, first}}}));
    CHECK(rejects({10, 1, {{2, first}}}));
    CHECK(rejects({10, 1, {{1, {0, 2, 1, 0}}}}));
    CHECK(rejects({10, 1, {{1, {1, 1, 1, 0}}}}));
    CHECK(rejects({10, 1, {{1, {1, 2, 0, 0}}}}));
    CHECK(rejects({10, 2, {{1, first}, {2, first}}}));

    constexpr auto limit = std::numeric_limits<std::uint64_t>::max();
    DeliverySchedule large(limit);
    CHECK(!large.restore({limit, 2, {{1, first}, {2, {1, 2, limit, 0}}}}));
    CHECK(large.restore({limit, limit - 1, {}}));
    CHECK(large.schedule({1, 2, limit, limit}) == limit && large.available() == 0);
    CHECK(large.arrive(limit, limit) && large.available() == limit);
    CHECK(!large.schedule(first) && large.available() == limit);
}
