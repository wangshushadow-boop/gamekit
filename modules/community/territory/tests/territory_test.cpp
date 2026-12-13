#include "gamekit/territory/territory.hpp"
#include <iostream>
#include <limits>

using namespace gamekit::territory;
#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << " " << #expr << '\n'; return 1; } } while (false)

int main() {
    TerritoryManager world;
    CHECK(!world.claim(0, 1) && !world.claim(10, 0));
    CHECK(!world.release(10, 0) && !world.transfer(10, 0, 1));
    CHECK(world.owner(10) == 0 && world.owned_count(0) == 0);
    CHECK(world.claim(10, 1) && world.claim(20, 1));
    CHECK(!world.claim(10, 1) && !world.claim(10, 2));
    CHECK(!world.release(10, 2) && !world.transfer(10, 2, 1));
    CHECK(!world.transfer(10, 1, 0) && !world.transfer(10, 1, 1));
    CHECK(world.owner(10) == 1 && world.owned_count(1) == 2);

    CHECK(!world.begin_contest(0, 2, 1) && !world.begin_contest(10, 0, 1));
    CHECK(!world.begin_contest(10, 1, 1) && !world.begin_contest(10, 2, 0));
    CHECK(world.begin_contest(10, 2, 5));
    CHECK(world.advance_contest(10, 2, 4) == ContestResult::progressed);
    CHECK(world.owner(10) == 1 && world.owned_count(2) == 0);
    const auto saved = world.capture();
    CHECK(!world.begin_contest(10, 3, 1) && !world.cancel_contest(10, 3));
    CHECK(world.advance_contest(10, 3, 1) == ContestResult::rejected);
    CHECK(world.advance_contest(10, 2, 0) == ContestResult::rejected);
    CHECK(!world.transfer(10, 2, 3) && !world.release(10, 2));
    CHECK(world.capture() == saved);
    auto next = world.config(10);
    CHECK(next && next->id == 10 && next->target == 5 && !world.config(20));
    next->target = 7;
    CHECK(world.validate_config(*next) && world.capture() == saved);
    CHECK(!world.validate_config({20, next->target}) && !world.apply_config({20, next->target}));
    CHECK(!world.validate_config({10, 4}) && !world.apply_config({10, 4}));
    CHECK(!world.apply_config({10, 3}) && world.capture() == saved);
    CHECK(world.apply_config(*next) && world.config(10) == next);
    CHECK(world.advance_contest(10, 2, 1) == ContestResult::progressed);
    CHECK(world.owner(10) == 1 && world.contest(10)->progress == 5);
    CHECK(world.apply_config({10, 6}) && world.owner(10) == 1);
    CHECK(world.advance_contest(10, 2, 1) == ContestResult::captured);
    CHECK(world.owner(10) == 2 && !world.config(10));

    CHECK(world.restore(saved));
    CHECK(world.cancel_contest(10, 2) && !world.cancel_contest(10, 2));
    CHECK(world.owner(10) == 1 && world.begin_contest(10, 2, 5));
    CHECK(world.contest(10)->progress == 0);
    CHECK(world.transfer(10, 1, 2) && !world.contest(10));
    CHECK(world.owner(10) == 2 && world.owned_count(1) == 1 && world.owned_count(2) == 1);
    CHECK(world.begin_contest(10, 3, 5) && world.release(10, 2));
    CHECK(!world.contest(10) && world.owner(10) == 0 && world.owned_count(2) == 0);
    CHECK(world.begin_contest(10, 3, 5) && world.claim(10, 2) && !world.contest(10));

    TerritoryManager other;
    CHECK(other.restore(saved) && other.capture() == saved);
    CHECK(other.advance_contest(10, 2, 1) == ContestResult::captured);
    CHECK(other.owner(10) == 2 && !other.contest(10));
    CHECK(other.advance_contest(10, 2, 1) == ContestResult::rejected);
    constexpr auto limit = std::numeric_limits<std::uint64_t>::max();
    CHECK(other.begin_contest(30, 3, limit));
    CHECK(other.advance_contest(30, 3, limit - 1) == ContestResult::progressed);
    CHECK(other.owner(30) == 0 && world.owner(30) == 0);
    CHECK(other.advance_contest(30, 3, 2) == ContestResult::captured);
    CHECK(other.owner(30) == 3 && world.owner(30) == 0);

    const auto before = world.capture();
    const auto rejects = [&](const TerritorySnapshot& invalid) {
        return !world.restore(invalid) && world.capture() == before;
    };
    CHECK(rejects({{{0, 1}}, {}}));
    CHECK(rejects({{{10, 0}}, {}}));
    CHECK(rejects({{}, {{0, {1, 1, 0}}}}));
    CHECK(rejects({{}, {{10, {0, 1, 0}}}}));
    CHECK(rejects({{}, {{10, {2, 0, 0}}}}));
    CHECK(rejects({{}, {{10, {2, 5, 5}}}}));
    CHECK(rejects({{}, {{10, {2, 5, 6}}}}));
    CHECK(rejects({{{10, 1}}, {{10, {1, 5, 4}}}}));
    CHECK(world.restore({}) && world.capture() == TerritorySnapshot{});
}
