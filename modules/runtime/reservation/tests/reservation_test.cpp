#include "gamekit/reservation/reservation.hpp"
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace gamekit::reservation;
#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << " " << #expr << '\n'; return 1; } } while (false)

bool invalid(ResourceId resource, std::uint32_t capacity) {
    try {
        ReservationPool pool(resource, capacity);
        return false;
    } catch (const std::invalid_argument&) { return true; }
}

int main() {
    CHECK(invalid(0, 1) && invalid(1, 0));
    ReservationPool pool(42, 2), other(43, 2);
    CHECK(!pool.validate_config({0}) && !pool.apply_config({0}));
    CHECK(pool.available() == 2 && pool.advance(10) && pool.advance(10));
    const auto first = pool.acquire(7, 5);
    CHECK(first && pool.valid(*first) && pool.available() == 1);
    const auto partial = pool.capture();
    CHECK(!pool.acquire(7, 8) && !pool.acquire(0, 5) && !pool.acquire(8, 0));
    CHECK(!pool.advance(9) && pool.capture() == partial);
    const auto second = pool.acquire(8, 3);
    CHECK(second && pool.valid(*second) && !pool.available());
    const auto full = pool.capture();
    CHECK(!pool.acquire(9, 1) && !pool.release({42, 8, first->serial}));
    const auto foreign = other.acquire(7, 5);
    CHECK(foreign && !pool.valid(*foreign) && !pool.release(*foreign) && pool.capture() == full);

    auto config = pool.config();
    config.capacity = 3;
    CHECK(pool.validate_config(config) && pool.capture() == full);
    CHECK(pool.apply_config(config) && pool.config().capacity == 3 && pool.available() == 1);
    auto expanded = full;
    expanded.capacity = 3;
    CHECK(pool.capture() == expanded);
    const auto extra = pool.acquire(9, 1);
    CHECK(extra && !pool.available());
    const auto occupied = pool.capture();
    CHECK(!pool.validate_config({2}) && !pool.apply_config({2}) && pool.capture() == occupied);
    CHECK(pool.release(*extra) && pool.apply_config({2}) && !pool.acquire(9, 1));

    CHECK(pool.advance(12) && pool.valid(*second) && !pool.available());
    CHECK(pool.advance(13) && !pool.valid(*second) && pool.valid(*first));
    const auto next = pool.acquire(8, 10);
    CHECK(next && !pool.release(*second) && pool.valid(*next));
    CHECK(pool.release(*first) && !pool.release(*first) && pool.available() == 1);
    CHECK(pool.acquire(7, 1) && !pool.release(*first));
    CHECK(pool.advance(30) && pool.available() == 2);

    ReservationPool restored(42, 2);
    CHECK(restored.restore(full) && restored.capture() == full);
    CHECK(restored.advance(13) && restored.valid(*first) && !restored.valid(*second));
    CHECK(pool.restore(partial) && pool.valid(*first));
    const auto replayed = pool.acquire(8, 3);
    CHECK(replayed && !pool.release(*second) && !pool.release(*next));
    const auto saved = pool.capture();
    const auto rejected = [&](const PoolSnapshot& bad) {
        return !pool.restore(bad) && pool.capture() == saved;
    };
    auto bad = full;
    bad.resource = 43;
    CHECK(rejected(bad));
    bad = full;
    bad.capacity = 3;
    CHECK(rejected(bad));
    bad = full;
    bad.active[9] = {++bad.last_serial, 11};
    CHECK(rejected(bad));
    bad = partial;
    bad.active[0] = {++bad.last_serial, 12};
    CHECK(rejected(bad));
    bad = full;
    bad.active.at(8).expires_at = bad.now;
    CHECK(rejected(bad));
    bad = full;
    bad.active.at(8).serial = first->serial;
    CHECK(rejected(bad));
    bad.active.at(8).serial = 0;
    CHECK(rejected(bad));
    bad = full;
    --bad.last_serial;
    CHECK(rejected(bad));

    constexpr auto max_tick = std::numeric_limits<Tick>::max();
    CHECK(pool.advance(max_tick - 1) && !pool.acquire(7, 2));
    CHECK(pool.acquire(7, 1) && pool.advance(max_tick) && pool.available() == 2);
    auto almost_exhausted = other.capture();
    almost_exhausted.last_serial = std::numeric_limits<std::uint64_t>::max() - 1;
    CHECK(other.restore(almost_exhausted));
    const auto last = other.acquire(9, 1);
    CHECK(last && last->serial == std::numeric_limits<std::uint64_t>::max());
    CHECK(other.release(*last) && !other.acquire(9, 1) && other.valid(*foreign));
}
