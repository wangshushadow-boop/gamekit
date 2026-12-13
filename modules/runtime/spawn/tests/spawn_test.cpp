#include "gamekit/spawn/spawn.hpp"
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace gamekit::spawn;
#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << " " << #expr << '\n'; return 1; } } while (false)

bool invalid(std::uint32_t limit, const std::vector<SpawnEntry>& entries, const std::vector<PointRule>& points) {
    try {
        SpawnPool pool(limit, entries, points);
        return false;
    } catch (const std::invalid_argument&) { return true; }
}

int main() {
    constexpr auto max_count = std::numeric_limits<std::uint32_t>::max();
    CHECK(fits_capacity(127, 1, 128) && fits_capacity(128, 0, 128));
    CHECK(!fits_capacity(129, 0, 128) && !fits_capacity(1, max_count, 128));
    std::vector<std::uint32_t> attempts;
    auto generate = [&](Attempt a) -> std::optional<int> {
        attempts.push_back(a.index + (a.preferred ? 100 : 0));
        if (a.index == 2) return 0;
        return std::nullopt;
    };
    CHECK(!find_point({0}, generate) && attempts.empty());
    CHECK(!find_point({2, 4}, generate));
    CHECK((attempts == std::vector<std::uint32_t>{100, 101}));
    attempts.clear();
    CHECK(find_point({4096, 2}, generate) == 0);
    CHECK((attempts == std::vector<std::uint32_t>{100, 101, 2}));

    SpawnPoint point(5);
    CHECK(!point.occupy(0, 0) && !point.release(0));
    CHECK(point.occupy(11, 0) && !point.occupy(12, 0));
    const auto busy = point.capture();
    constexpr auto last = std::numeric_limits<Tick>::max();
    CHECK(!point.release(last - 4) && point.capture() == busy);
    CHECK(point.release(last - 5) && !point.available(last - 1) && point.available(last));
    CHECK(!point.restore({5, 1, 4}) && !point.restore({4, 0, 0}));
    CHECK(point.capture().ready_at == last && point.restore(busy));
    CHECK(point.release(0) && !point.occupy(11, 4) && point.occupy(11, 5));
    CHECK(point.release(5));
    auto delay = point.config();
    delay.respawn_delay = 20;
    CHECK(point.validate_config(delay) && point.config().respawn_delay == 5);
    CHECK(point.apply_config(delay) && point.config() == delay);
    CHECK(point.restore(point.capture()) && !point.available(9) && point.occupy(11, 10));
    CHECK(point.release(10) && !point.available(29) && point.available(30));

    const std::vector<SpawnEntry> entries{{11, 1}, {12, 3}};
    const std::vector<PointRule> points{{1, 5}, {2, 0}, {3, 7}};
    CHECK(invalid(0, entries, points) && invalid(4, entries, points));
    CHECK(invalid(1, {}, points) && invalid(1, entries, {}));
    CHECK(invalid(1, {{0, 1}}, points) && invalid(1, {{1, 0}}, points));
    CHECK(invalid(1, {{1, 1}, {1, 2}}, points));
    CHECK(invalid(1, entries, {{0, 2}}) && invalid(1, entries, {{1, 2}, {1, 3}}));

    SpawnPool a(2, entries, points), b(2, entries, points);
    CHECK(a.choose(0) == 11 && a.choose(std::nextafter(.25, 0.)) == 11);
    CHECK(a.choose(.25) == 12 && a.choose(std::nextafter(1., 0.)) == 12);
    CHECK(!a.choose(-.1) && !a.choose(1.) && !a.choose(std::numeric_limits<double>::quiet_NaN()));
    SpawnPool large(1, {{1, max_count}, {2, max_count}}, points);
    CHECK(large.choose(.5) == 2);
    CHECK(!a.available(4, 0) && !a.occupy(4, 11, 0) && !a.release(4, 0));
    CHECK(!a.occupy(1, 999, 0) && a.active() == 0);
    CHECK(a.occupy(1, 11, 0) && !a.occupy(1, 12, 0) && a.occupy(2, 11, 0));
    CHECK(!a.available(3, 1) && !a.occupy(3, 12, 1) && a.active() == 2);
    CHECK(a.release(1, 10) && !a.release(1, 11) && a.active() == 1);
    CHECK(!a.available(1, 14) && a.available(1, 15) && a.available(3, 14));
    const auto saved = a.capture();
    CHECK(b.active() == 0 && b.available(1, 0));
    CHECK(b.restore(saved) && b.capture() == saved && b.active() == 1);
    CHECK(!b.occupy(1, 12, 14) && b.occupy(1, 12, 15));
    CHECK(b.release(2, 15) && b.occupy(2, 11, 15));
    CHECK(a.capture() == saved);

    const auto rejected = [&](const PoolSnapshot& bad) {
        return !a.restore(bad) && a.capture() == saved && a.active() == 1;
    };
    auto bad = saved;
    bad.max_active = 1;
    CHECK(rejected(bad));
    bad = saved;
    bad.entries[0].weight = 2;
    CHECK(rejected(bad));
    bad = saved;
    bad.points.erase(3);
    CHECK(rejected(bad));
    bad = saved;
    bad.points.at(3).respawn_delay = 1;
    CHECK(rejected(bad));
    bad = saved;
    bad.points.at(2).entry = 999;
    CHECK(rejected(bad));
    bad = saved;
    bad.points.at(1).entry = 12;
    CHECK(rejected(bad));

    CHECK(a.occupy(3, 12, 14));
    auto rules = a.config();
    rules.max_active = 1;
    rules.entries[0].weight = 3;
    rules.points[0].respawn_delay = 20;
    rules.points[1].respawn_delay = 2;
    const auto before = a.capture();
    CHECK(a.validate_config(rules) && a.capture() == before && a.choose(.25) == 12);
    const auto invalid_update = [&](const PoolConfig& update) {
        return !a.validate_config(update) && !a.apply_config(update) && a.capture() == before &&
               a.active() == 2 && a.choose(.25) == 12;
    };
    auto wrong = rules;
    wrong.max_active = 4;
    CHECK(invalid_update(wrong));
    wrong = rules;
    wrong.entries[1].weight = 0;
    CHECK(invalid_update(wrong));
    wrong = rules;
    wrong.entries[0].id = 99;
    CHECK(invalid_update(wrong));
    wrong = rules;
    wrong.points[2].id = 1;
    CHECK(invalid_update(wrong));

    CHECK(a.apply_config(rules) && a.config() == rules);
    CHECK(a.choose(.25) == 11 && a.choose(.5) == 12);
    CHECK(a.active() == 2 && !a.available(1, 15) && !a.occupy(1, 11, 15));
    const auto tuned = a.capture();
    CHECK(tuned.points.at(1).ready_at == 15 && b.apply_config(rules));
    CHECK(b.restore(tuned) && b.capture() == tuned && b.active() == 2);
    CHECK(b.release(2, 15) && !b.available(1, 15));
    CHECK(b.release(3, 15) && !b.available(2, 16) && b.available(2, 17));
    CHECK(b.occupy(1, 11, 17) && b.release(1, 17));
    CHECK(!b.available(1, 36) && b.available(1, 37));
}
