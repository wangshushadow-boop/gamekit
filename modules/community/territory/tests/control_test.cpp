#include "gamekit/territory/control.hpp"
#include <iostream>
#include <limits>

using namespace gamekit::territory;
#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << " " << #expr << '\n'; return 1; } } while (false)

int main() {
    TerritoryManager titles;
    ControlManager points;
    constexpr ControlConfig rules{5, 10};
    CHECK(titles.claim(10, 1));
    CHECK(!points.begin_contest(0, 1, rules, {2}));
    CHECK(!points.begin_contest(10, 0, rules, {2}));
    CHECK(!points.begin_contest(10, 1, {0, 10}, {2}));
    CHECK(!points.begin_contest(10, 1, {5, 0}, {2}));
    CHECK(!points.begin_contest(10, 1, rules, {}));
    CHECK(!points.begin_contest(10, 1, rules, {2, 0}));
    CHECK(!points.begin_contest(10, 1, rules, {2, 2}));
    CHECK(points.capture() == ControlSnapshot{});

    CHECK(points.advance(100));
    CHECK(points.begin_contest(10, 1, rules, {2, 3, 4}));
    CHECK(points.advance_contest(10, 1, 2, 1) == ContestResult::progressed);
    CHECK(points.advance_contest(10, 1, 3, 4) == ContestResult::progressed);
    const auto race = points.contest(10);
    CHECK(race && race->progress.at(2) == 1 && race->progress.at(3) == 4 && race->progress.at(4) == 0);
    CHECK(points.config(10, 1) == rules && !points.config(10, 2));
    const auto ongoing = points.capture();
    CHECK(!points.begin_contest(10, 2, rules, {5}));
    CHECK(points.advance_contest(10, 2, 2, 5) == ContestResult::rejected);
    CHECK(points.advance_contest(10, 1, 5, 5) == ContestResult::rejected);
    CHECK(points.advance_contest(10, 1, 2, 0) == ContestResult::rejected);
    CHECK(!points.cancel_contest(10, 2));
    CHECK(!points.apply_config(10, 2, rules) && !points.apply_config(10, 1, {6, 0}));
    CHECK(!points.validate_config(10, 1, {4, 10}) && !points.apply_config(10, 1, {4, 10}));
    constexpr ControlConfig changed{6, 12};
    CHECK(points.validate_config(10, 1, changed) && points.capture() == ongoing);
    CHECK(points.apply_config(10, 1, changed) && points.config(10, 1) == changed);
    CHECK(points.advance_contest(10, 1, 3, 1) == ContestResult::progressed && !points.control(10));
    CHECK(points.advance_contest(10, 1, 2, 5) == ContestResult::captured);
    const Control first{1, 2, 112};
    CHECK(points.control(10) == first && !points.contest(10) && !points.config(10, 1));
    CHECK(points.advance_contest(10, 1, 3, 1) == ContestResult::rejected);
    CHECK(!points.begin_contest(10, 1, rules, {3}) && titles.owner(10) == 1);

    CHECK(points.begin_contest(10, 2, rules, {2, 3}));
    CHECK(points.cancel_contest(10, 2) && !points.cancel_contest(10, 2));
    CHECK(!points.begin_contest(10, 2, rules, {3}) && points.control(10) == first);
    CHECK(points.begin_contest(10, 3, rules, {2, 3}));
    CHECK(points.advance_contest(10, 1, 3, 5) == ContestResult::rejected);
    CHECK(points.advance(111) && points.control(10) == first);
    const auto saved = points.capture();
    ControlManager copy;
    CHECK(copy.restore(saved) && copy.capture() == saved);
    CHECK(copy.advance(112) && !copy.control(10) && copy.contest(10));
    CHECK(copy.advance(112) && copy.advance_contest(10, 3, 2, 5) == ContestResult::captured);
    CHECK(points.capture() == saved);
    CHECK(!points.advance(110) && points.capture() == saved);
    CHECK(points.advance_contest(10, 3, 3, 9) == ContestResult::captured);
    const Control second{3, 3, 121};
    CHECK(points.advance(112) && points.control(10) == second);
    CHECK(points.begin_contest(20, 1, rules, {5}));
    CHECK(points.advance_contest(20, 1, 5, 5) == ContestResult::captured);
    CHECK(points.advance(121) && !points.control(10) && points.control(20));
    CHECK(points.advance(130) && !points.control(20) && titles.owner(10) == 1);
    CHECK(!points.begin_contest(10, 3, rules, {3}));

    constexpr auto limit = std::numeric_limits<Tick>::max();
    CHECK(points.advance(limit - 1) && points.begin_contest(10, 4, {limit, 2}, {2}));
    CHECK(points.advance_contest(10, 4, 2, limit - 1) == ContestResult::progressed);
    const auto before = points.capture();
    CHECK(points.advance_contest(10, 4, 2, limit) == ContestResult::rejected && points.capture() == before);
    CHECK(points.apply_config(10, 4, {limit, 1}));
    CHECK(points.advance_contest(10, 4, 2, limit) == ContestResult::captured);
    CHECK(points.advance(limit) && !points.control(10));

    const auto final_state = points.capture();
    const auto rejects = [&](auto corrupt) {
        auto invalid = saved;
        corrupt(invalid);
        return !points.restore(invalid) && points.capture() == final_state;
    };
    CHECK(rejects([](auto& s) { s.last_round[0] = 1; }));
    CHECK(rejects([](auto& s) { s.last_round[20] = 0; }));
    CHECK(rejects([](auto& s) { s.last_round.clear(); }));
    CHECK(rejects([](auto& s) { s.contests.at(10).round = 2; }));
    CHECK(rejects([](auto& s) { s.contests.at(10).config.duration = 0; }));
    CHECK(rejects([](auto& s) { s.contests.at(10).progress.clear(); }));
    CHECK(rejects([](auto& s) { s.contests.at(10).progress[0] = 1; }));
    CHECK(rejects([](auto& s) { s.contests.at(10).progress[2] = 5; }));
    CHECK(rejects([](auto& s) { s.controls.at(10).controller = 0; }));
    CHECK(rejects([](auto& s) { s.controls.at(10).round = 0; }));
    CHECK(rejects([](auto& s) { s.controls.at(10).round = 3; }));
    CHECK(rejects([](auto& s) { s.controls.at(10).round = 4; }));
    CHECK(rejects([](auto& s) { s.controls.at(10).expires_at = s.now; }));
    CHECK(rejects([](auto& s) { s.controls[20] = s.controls.at(10); }));
    CHECK(points.restore(final_state) && !points.begin_contest(10, 4, rules, {3}));
    CHECK(points.restore({}) && points.capture() == ControlSnapshot{});
}
