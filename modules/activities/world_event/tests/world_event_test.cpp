#include "gamekit/world_event/world_event.hpp"
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace gamekit::world_event;
#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << " " << #expr << '\n'; return 1; } } while (false)

bool invalid(const Schedule& schedule) {
    try {
        WorldEvent event(schedule);
        return false;
    } catch (const std::invalid_argument&) {
        return true;
    }
}

int main() {
    CHECK(invalid({0, {1}, 3}));
    CHECK(invalid({1, {}, 3}));
    CHECK(invalid({1, {1, 1}, 3}));
    CHECK(invalid({1, {2, 1}, 3}));
    CHECK(invalid({1, {1, 3}, 3}));
    CHECK(invalid({1, {4}, 3}));

    const Schedule schedule{7, {10, 20, 30}, 40};
    const std::vector<Transition> expected{
        {TransitionKind::started, 10, 1}, {TransitionKind::phase_changed, 20, 2},
        {TransitionKind::phase_changed, 30, 3}, {TransitionKind::ended, 40, 0}
    };
    WorldEvent event(schedule);
    const auto initial = event.capture();
    CHECK(!initial.now && !event.ended() && event.phase() == 0);
    const auto waiting = event.advance(9);
    CHECK(waiting && waiting->empty() && event.phase() == 0);
    std::vector<Transition> observed;
    for (Tick tick = 10; tick <= 40; ++tick) {
        const auto changes = event.advance(tick);
        CHECK(changes && changes->size() == (tick % 10 == 0 ? 1u : 0u));
        observed.insert(observed.end(), changes->begin(), changes->end());
        CHECK(event.phase() == (tick < 40 ? tick / 10 : 0));
        CHECK(event.ended() == (tick == 40));
        const auto before = event.capture();
        const auto repeat = event.advance(tick);
        CHECK(repeat && repeat->empty() && !event.advance(tick - 1));
        CHECK(event.capture() == before);
    }
    CHECK(observed == expected);
    WorldEvent other(schedule);
    CHECK(other.advance(50) == expected);
    CHECK(other.restore(event.capture()) && other.ended());
    const auto late = other.advance(60);
    CHECK(late && late->empty());

    CHECK(other.restore(initial) && other.capture() == initial);
    const auto first = other.advance(25);
    CHECK(first == std::vector<Transition>(expected.begin(), expected.begin() + 2));
    CHECK(other.phase() == 2 && event.ended());
    CHECK(event.restore(other.capture()) && event.phase() == 2);
    CHECK(event.advance(40) == std::vector<Transition>(expected.begin() + 2, expected.end()));
    CHECK(!other.ended());

    const auto before = other.capture();
    const auto rejects = [&](const EventSnapshot& snapshot) {
        return !other.restore(snapshot) && other.capture() == before;
    };
    CHECK(rejects({{8, {10, 20, 30}, 40}, 25, 2}));
    CHECK(rejects({{7, {10, 21, 30}, 40}, 25, 2}));
    CHECK(rejects({{7, {10, 20, 30}, 41}, 25, 2}));
    CHECK(rejects({schedule, std::nullopt, 1}));
    CHECK(rejects({schedule, 19, 2}));
    CHECK(rejects({schedule, 20, 1}));
    CHECK(rejects({schedule, 40, 4}));

    const auto rejects_schedule = [&](const Schedule& candidate) {
        const auto saved = other.capture();
        return !other.validate_config(candidate) && !other.apply_config(candidate) && other.capture() == saved;
    };
    CHECK(rejects_schedule({8, {10, 20, 30}, 40}));
    CHECK(rejects_schedule({7, {11, 20, 30}, 40}));
    CHECK(rejects_schedule({7, {10}, 40}));
    CHECK(rejects_schedule({7, {10, 20, 25}, 40}));
    CHECK(rejects_schedule({7, {10, 20}, 25}));
    CHECK(rejects_schedule({7, {10, 20, 35, 35}, 40}));
    auto updated = other.config();
    updated.phase_starts = {10, 20, 27, 32};
    updated.ends_at = 35;
    CHECK(other.validate_config(updated) && other.capture() == before);
    CHECK(other.apply_config(updated) && other.config() == updated);
    CHECK(other.capture().now == before.now && other.phase() == 2 && !other.restore(before));
    const std::vector<Transition> remaining{
        {TransitionKind::phase_changed, 27, 3}, {TransitionKind::phase_changed, 32, 4},
        {TransitionKind::ended, 35, 0}
    };
    CHECK(other.advance(40) == remaining && other.ended());
    CHECK(rejects_schedule({7, {10, 20, 27, 32}, 36}));
    CHECK(rejects_schedule({7, {10, 20, 27, 32}, 41}));
    CHECK(other.apply_config(updated) && other.ended());

    constexpr Tick limit = std::numeric_limits<Tick>::max();
    WorldEvent single({1, {1}, limit});
    CHECK(single.apply_config({1, {0}, limit}));
    const auto start = single.advance(0);
    CHECK(start && start->size() == 1 && single.phase() == 1);
    CHECK(single.restore(single.capture()));
    const auto zero = single.advance(0);
    CHECK(zero && zero->empty());
    const auto finish = single.advance(limit);
    CHECK(finish && finish->size() == 1 && finish->front().tick == limit && single.ended());
}
