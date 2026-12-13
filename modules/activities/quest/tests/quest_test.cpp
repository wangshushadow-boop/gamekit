#include "gamekit/quest/quest.hpp"
#include <iostream>
#include <limits>

using namespace gamekit::quest;
#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << " " << #expr << '\n'; return 1; } } while (false)

int main() {
    Quest once;
    const auto initial = once.capture();
    CHECK(once.status() == Status::initial && once.available(0));
    CHECK(!once.complete(0, true, 0) && !once.abandon(0, 0) && once.capture() == initial);
    const auto first = once.accept(4);
    CHECK(first == 1 && once.status() == Status::active);
    const auto active = once.capture();
    CHECK(!once.available(4) && !once.accept(5));
    CHECK(!once.complete(*first, false, 5) && !once.complete(*first, true, 3));
    CHECK(!once.abandon(*first, 3) && !once.abandon(0, 5) && once.capture() == active);
    CHECK(once.abandon(*first, 6) && once.status() == Status::abandoned);
    CHECK(!once.abandon(*first, 6) && !once.accept(5) && once.completions() == 0);
    const auto second = once.accept(6);
    CHECK(second == 2 && !once.complete(*first, true, 6) && !once.abandon(*first, 6));
    CHECK(once.complete(*second, true, 6) && once.status() == Status::completed);
    CHECK(!once.complete(*second, true, 6) && !once.accept(99) && once.completions() == 1);

    Quest repeat(2, 5);
    CHECK(repeat.accept(0) == 1 && repeat.complete(1, true, 1));
    CHECK(!repeat.available(0) && !repeat.accept(5) && repeat.available(6));
    CHECK(repeat.accept(6) == 2 && !repeat.complete(1, true, 7));
    const auto resumed = repeat.capture();
    Quest copy(2, 5);
    CHECK(copy.restore(resumed) && copy.complete(2, true, 7));
    CHECK(copy.completions() == 2 && !copy.accept(12));
    CHECK(repeat.capture() == resumed && repeat.restore(copy.capture()));
    CHECK(!repeat.restore(active) && repeat.capture() == copy.capture());
    CHECK(once.restore(active) && once.restore(initial) && once.capture() == initial);

    const auto saved = copy.capture();
    CHECK(!copy.restore({2, 4, Status::initial}));
    CHECK(!copy.restore({2, 5, Status::initial, 0, 0, 1}));
    CHECK(!copy.restore({2, 5, static_cast<Status>(42), 1, 0, 0}));
    CHECK(!copy.restore({2, 5, Status::active, 1, 1, 5}));
    CHECK(!copy.restore({2, 5, Status::abandoned, 3, 2, 10}));
    CHECK(!copy.restore({2, 5, Status::completed, 1, 0, 0}));
    CHECK(!copy.restore({2, 5, Status::completed, 1, 2, 5}));
    CHECK(!copy.restore({2, 5, Status::completed, 3, 3, 10}));
    CHECK(!copy.restore({2, 5, Status::completed, 2, 2, 4}));
    CHECK(!copy.restore({2, 5, Status::active, 2, 1, 4}) && copy.capture() == saved);
    CHECK(copy.restore({2, 5, Status::abandoned, 2, 1, 5}) && copy.available(5));

    Quest tuned;
    CHECK(tuned.accept(0) == 1 && tuned.complete(1, true, 0));
    auto rules = tuned.config();
    rules.max_completions = 0;
    rules.cooldown = 4;
    CHECK(tuned.validate_config(rules) && !tuned.available(4));
    CHECK(tuned.apply_config(rules) && tuned.config() == rules);
    CHECK(!tuned.available(3) && tuned.accept(4) == 2);
    const auto in_progress = tuned.capture();
    CHECK(!tuned.validate_config({1, 0}) && !tuned.apply_config({1, 0}));
    CHECK(!tuned.validate_config({3, 5}) && !tuned.apply_config({3, 5}));
    CHECK(tuned.capture() == in_progress);
    CHECK(tuned.apply_config({3, 2}) && tuned.complete(2, true, 4));
    CHECK(tuned.completions() == 2 && !tuned.available(5) && tuned.available(6));
    Quest restored(3, 2);
    CHECK(restored.restore(tuned.capture()) && restored.available(6));
    CHECK(tuned.apply_config({2, 2}) && !tuned.available(6));
    CHECK(!tuned.restore(restored.capture()));

    constexpr auto maximum = std::numeric_limits<Tick>::max();
    Quest delayed(0, maximum);
    CHECK(delayed.accept(0) == 1 && delayed.complete(1, true, 0));
    CHECK(!delayed.accept(maximum - 1) && delayed.accept(maximum) == 2);
    CHECK(delayed.complete(2, true, maximum) && !delayed.available(maximum));
    CHECK(delayed.restore(delayed.capture()));
    CHECK(!delayed.restore({0, maximum, Status::completed, 3, 3, maximum}));
    Quest unlimited(0);
    CHECK(unlimited.accept(0) == 1 && unlimited.complete(1, true, 0) && unlimited.accept(0) == 2);
    CHECK(unlimited.restore({0, 0, Status::active, maximum, maximum - 1, maximum}));
    CHECK(unlimited.complete(maximum, true, maximum) && unlimited.completions() == maximum);
    CHECK(!unlimited.accept(maximum));
}
