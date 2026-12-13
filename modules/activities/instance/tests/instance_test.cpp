#include "gamekit/instance/instance.hpp"
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace gamekit::instance;
#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << " " << #expr << '\n'; return 1; } } while (false)

int main() {
    try { Challenge invalid(0, 2); return 1; } catch (const std::invalid_argument&) {}
    try { Challenge invalid(1, 0); return 1; } catch (const std::invalid_argument&) {}

    Challenge a(10, 2), b(20, 2);
    const auto first = a.run();
    const auto empty = a.capture();
    CHECK(first.instance == 10 && first.generation == 1);
    CHECK(!a.admit(first, 0, true) && !a.admit(first, 7, false));
    CHECK(!a.admit(b.run(), 7, true) && !a.reset(b.run()));
    CHECK(a.advance(first, 0, 1) == AdvanceResult::rejected);
    CHECK(a.advance(first, 7, 1) == AdvanceResult::rejected);
    CHECK(a.capture() == empty);

    CHECK(a.admit(first, 7, true) && b.admit(b.run(), 8, true));
    CHECK(a.advance(first, 7, 0) == AdvanceResult::rejected);
    CHECK(a.advance(first, 7, 2) == AdvanceResult::rejected);
    CHECK(a.advance(first, 7, 1) == AdvanceResult::progressed);
    CHECK(a.cleared() == 1 && !a.completed() && b.cleared() == 0);
    const auto saved = a.capture();
    CHECK(!a.admit(first, 8, true) && !a.admit(first, 7, false));
    CHECK(a.admit(first, 7, true));
    CHECK(a.advance(first, 7, 1) == AdvanceResult::rejected);
    CHECK(a.advance(first, 8, 2) == AdvanceResult::rejected);
    CHECK(a.advance(b.run(), 7, 2) == AdvanceResult::rejected);
    CHECK(a.capture() == saved);

    Challenge copy(10, 2);
    CHECK(copy.restore(saved) && copy.capture() == saved);
    CHECK(copy.advance(first, 7, 2) == AdvanceResult::completed);
    CHECK(copy.completed() && copy.admit(first, 7, true));
    CHECK(copy.advance(first, 7, 2) == AdvanceResult::rejected);
    CHECK(!copy.restore(saved) && copy.completed() && a.capture() == saved);

    Challenge tuned(10, 2);
    CHECK(tuned.restore(saved));
    auto config = tuned.config();
    config.stages = 3;
    CHECK(tuned.validate_config(config) && tuned.capture() == saved);
    CHECK(tuned.apply_config(config) && tuned.config().stages == 3);
    CHECK(!tuned.restore(saved));
    CHECK(tuned.advance(first, 7, 2) == AdvanceResult::progressed);
    const auto progress = tuned.capture();
    CHECK(!tuned.validate_config({2}) && !tuned.apply_config({2}));
    CHECK(!tuned.apply_config({1}) && tuned.capture() == progress);
    CHECK(tuned.advance(first, 7, 3) == AdvanceResult::completed);
    const auto finished = tuned.capture();
    CHECK(tuned.apply_config(config) && !tuned.apply_config({4}));
    CHECK(tuned.capture() == finished && tuned.completed());
    CHECK(tuned.reset(first) && !tuned.apply_config({0}));
    CHECK(tuned.apply_config({1}) && tuned.admit(tuned.run(), 8, true));
    CHECK(tuned.advance(tuned.run(), 8, 1) == AdvanceResult::completed);

    const auto rejects = [&](ChallengeSnapshot bad) {
        return !a.restore(bad) && a.capture() == saved;
    };
    CHECK(rejects(b.capture()) && rejects(empty));
    CHECK(rejects({{10, 0}, 2, 7, 1}));
    CHECK(rejects({first, 3, 7, 1}));
    CHECK(rejects({first, 2, 8, 1}));
    CHECK(rejects({{10, 2}, 2, 0, 1}));
    CHECK(rejects({{10, 2}, 2, 7, 3}));

    CHECK(a.reset(first));
    const auto second = a.run();
    CHECK(second.generation == 2 && !a.party() && !a.cleared());
    CHECK(!a.admit(first, 8, true) && !a.restore(saved));
    CHECK(a.admit(second, 7, true));
    CHECK(a.advance(first, 7, 1) == AdvanceResult::rejected && !a.reset(first));
    CHECK(a.advance(second, 7, 1) == AdvanceResult::progressed);
    CHECK(a.reset(second) && a.admit(a.run(), 8, true));
    CHECK(b.advance(b.run(), 8, 1) == AdvanceResult::progressed && !a.cleared());

    constexpr auto last = std::numeric_limits<std::uint64_t>::max();
    constexpr auto stages = std::numeric_limits<std::uint32_t>::max();
    Challenge limit(1, stages);
    CHECK(limit.restore({{1, last}, stages, 7, stages - 1}));
    CHECK(limit.advance(limit.run(), 7, stages) == AdvanceResult::completed);
    const auto done = limit.capture();
    CHECK(limit.advance(limit.run(), 7, 0) == AdvanceResult::rejected);
    CHECK(!limit.reset(limit.run()) && limit.capture() == done);
}
