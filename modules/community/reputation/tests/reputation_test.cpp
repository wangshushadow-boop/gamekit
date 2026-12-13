#include "gamekit/reputation/reputation.hpp"
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace gamekit::reputation;
#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << " " << #expr << '\n'; return 1; } } while (false)

bool invalid(const Rules& rules, Score initial = 0) {
    try {
        Reputation value(rules, initial);
        return false;
    } catch (const std::invalid_argument&) { return true; }
}

int main() {
    CHECK(invalid({1, -1}) && invalid({1, 2}) && invalid({-4, -2}, -1));
    CHECK(invalid({-5, 5, {-5}}) && invalid({-5, 5, {6}}));
    CHECK(invalid({-5, 5, {2, 2}}) && invalid({-5, 5, {2, -2}}));

    Rules rules{-10, 10, {-5, 0, 10}};
    Reputation a(rules, -6), b(rules);
    rules.thresholds.clear();
    CHECK(a.score() == -6 && a.level() == 0);
    const auto first = a.adjust(1);
    CHECK(first.before == -6 && first.after == -5 && first.previous_level == 0 && first.level == 1);
    CHECK(a.adjust(15).level == 3 && a.score() == 10);
    CHECK(a.adjust(1).after == 10 && a.adjust(0).level == 3);
    const auto drop = a.adjust(-30);
    CHECK(drop.before == 10 && drop.after == -10 && drop.previous_level == 3 && drop.level == 0);
    CHECK(a.adjust(-1).after == -10 && b.score() == 0 && b.level() == 2);

    const auto saved = a.capture();
    CHECK(b.restore(saved) && b.capture() == saved && b.level() == 0);
    CHECK(b.adjust(12).after == 2 && a.capture() == saved);
    auto bad = saved;
    bad.score = 11;
    CHECK(!b.restore(bad));
    bad.score = -11;
    CHECK(!b.restore(bad));
    bad = saved;
    bad.rules.thresholds[0] = -4;
    CHECK(!b.restore(bad));
    bad = saved;
    bad.rules.minimum = -12;
    CHECK(!b.restore(bad) && b.score() == 2 && b.level() == 2);

    const auto before = b.capture();
    auto next = b.config();
    next.maximum = 4;
    next.thresholds = {2, 4};
    CHECK(b.validate_config(next) && b.capture() == before);
    CHECK(b.apply_config(next) && b.config() == next && b.score() == 2 && b.level() == 1);
    CHECK(!b.restore(before) && a.capture() == saved);
    const auto updated = b.capture();
    for (const Rules& rejected : {Rules{3, 4}, Rules{0, 1}, Rules{0, 4, {0}},
                                  Rules{0, 4, {5}}, Rules{0, 4, {1, 1}}, Rules{0, 4, {2, 1}}}) {
        CHECK(!b.validate_config(rejected) && !b.apply_config(rejected));
        CHECK(b.capture() == updated);
    }
    CHECK(b.adjust(10).after == 4 && b.level() == 2);
    CHECK(b.apply_config({4, 4}) && b.adjust(-10).after == 4 && b.level() == 0);

    constexpr auto low = std::numeric_limits<Score>::min();
    constexpr auto high = std::numeric_limits<Score>::max();
    Reputation full({low, high, {0, high}});
    CHECK(full.adjust(low).after == low && full.adjust(low).after == low);
    CHECK(full.adjust(high).after == -1 && full.adjust(high).after == high - 1);
    CHECK(full.adjust(2).after == high && full.adjust(high).level == 2);
    CHECK(full.adjust(low).after == -1 && full.adjust(low).after == low);
    Reputation negative({-90, -10}, -30);
    CHECK(negative.adjust(low).after == -90 && negative.adjust(high).after == -10);
    Reputation positive({10, 90}, 30);
    CHECK(positive.adjust(high).after == 90 && positive.adjust(low).after == 10);
    Reputation fixed({5, 5}, 5);
    CHECK(fixed.adjust(high).after == 5 && fixed.adjust(low).after == 5 && fixed.level() == 0);
}
