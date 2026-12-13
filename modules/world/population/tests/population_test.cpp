#include "gamekit/population/population.hpp"
#include <iostream>
#include <limits>

using namespace gamekit::population;
#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << " " << #expr << '\n'; return 1; } } while (false)

int main() {
    Population town;
    CHECK(town.stats() == PopulationStats{} && !town.job(1));
    CHECK(!town.move_in(0) && !town.move_in(-1) && !town.move_out(1));
    CHECK(!town.config(1));
    CHECK(!town.apply_config({0, 3}) && !town.apply_config({1, -1}));
    CHECK(!town.assign(1, 1) && !town.unassign(1, 1));
    CHECK(town.capture() == PopulationSnapshot{});

    CHECK(town.apply_config({1, 3}) && town.apply_config({2, 5}));
    CHECK(!town.assign(1, 1));
    CHECK(town.move_in(4) && town.move_in(2));
    CHECK(town.assign(1, 2) && town.assign(1, 1));
    CHECK(town.assign(2, 2));
    CHECK((town.stats() == PopulationStats{6, 0, 6, 5, 1}));
    const auto saved = town.capture();
    CHECK(!town.assign(1, 1) && !town.assign(2, 2));
    CHECK(!town.assign(2, 0) && !town.assign(2, -1));
    CHECK(!town.unassign(2, 0) && !town.unassign(2, -1) && !town.unassign(2, 3));
    CHECK(!town.move_out(2) && !town.move_out(0) && !town.move_out(-1));
    CHECK(!town.validate_config({1, 2}) && !town.validate_config({2, 0}));
    CHECK(!town.apply_config({1, 2}) && !town.apply_config({2, 0}));
    CHECK(town.capture() == saved);

    auto expanded = town.config(1);
    CHECK((expanded == JobConfig{1, 3}));
    expanded->capacity = 4;
    CHECK(town.validate_config(*expanded) && town.capture() == saved);
    CHECK(town.apply_config(*expanded) && town.config(1) == expanded);
    CHECK((town.job(1) == Job{4, 3} && town.job(2) == Job{5, 2}));
    CHECK(town.assign(1, 1) && town.unassign(1, 1));

    CHECK(town.move_out(1) && !town.move_out(1));
    CHECK(town.unassign(1, 3) && town.move_out(3));
    CHECK(town.apply_config({1, 0}) && town.apply_config({1, 0}) && !town.job(1) && !town.config(1));
    CHECK(town.apply_config({2, 2}) && (town.job(2) == Job{2, 2}));
    CHECK((town.stats() == PopulationStats{6, 4, 2, 2, 0}));

    Population other;
    CHECK(other.restore(town.capture()) && other.stats() == town.stats());
    CHECK(other.unassign(2, 2) && other.move_out(2));
    CHECK(other.stats().residents == 0 && town.stats().employed == 2);
    CHECK(other.restore(saved) && other.capture() == saved);
    CHECK(other.assign(2, 1) && !other.assign(2, 1));

    constexpr auto limit = std::numeric_limits<Count>::max();
    const auto before = town.capture();
    const auto rejects = [&](const PopulationSnapshot& invalid) {
        return !town.restore(invalid) && town.capture() == before;
    };
    CHECK(rejects({-1, 0, {}}) && rejects({1, -1, {}}) && rejects({1, 2, {}}));
    CHECK(rejects({1, 0, {{0, {1, 0}}}}));
    CHECK(rejects({1, 0, {{1, {0, 0}}}}));
    CHECK(rejects({1, 0, {{1, {1, -1}}}}));
    CHECK(rejects({3, 0, {{1, {1, 2}}}}));
    CHECK(rejects({3, 2, {{1, {1, 1}}, {2, {1, 1}}}}));
    CHECK(rejects({limit, 0, {{1, {limit, limit}}, {2, {1, 1}}}}));

    CHECK(town.restore({}) && town.capture() == PopulationSnapshot{});
    CHECK(town.move_in(limit) && !town.move_in(1));
    CHECK(town.apply_config({1, limit}) && town.assign(1, 1));
    CHECK(!town.assign(1, limit) && town.assign(1, limit - 1));
    CHECK(town.stats().employed == limit && town.unassign(1, limit));
    CHECK(town.move_out(limit) && !town.move_in(1));
    CHECK((town.stats() == PopulationStats{limit, limit, 0, 0, 0}));
}
