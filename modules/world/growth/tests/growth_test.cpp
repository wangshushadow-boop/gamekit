#include "gamekit/growth/growth.hpp"
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace gamekit::growth;
#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << " " << #expr << '\n'; return 1; } } while (false)

template<class F>
bool rejected(F operation) {
    try {
        operation();
    } catch (const std::invalid_argument&) {
        return true;
    }
    return false;
}

int main() {
    double stages[] = {2, 7};
    const Cycle plant(10, stages), mineral(60);
    stages[0] = 1;
    const auto seed = plant.progress(plant.duration_s());
    CHECK(seed.stage == 0 && seed.fraction == 0 && !seed.mature);
    CHECK(plant.progress(std::nextafter(8., 10.)).stage == 0);
    CHECK(plant.progress(8).stage == 1 && plant.progress(8).fraction == .2);
    CHECK(plant.progress(3).stage == 2);
    CHECK(!plant.progress(1e-20).mature);
    const auto ripe = plant.progress(0);
    CHECK(ripe.stage == 3 && ripe.fraction == 1 && ripe.mature);
    CHECK(mineral.progress(3).stage == 0 && mineral.progress(0).stage == 1);

    const Interval segments[] = {{1, 2}, {100, 0}, {4, .5}, {3}};
    const auto offline = advance_segments(10, segments);
    CHECK(offline == 3 && advance_segments(offline, {}) == offline);
    double online = 10;
    for (auto segment : segments) online = advance(online, segment);
    CHECK(online == offline && advance(online, {0, 5}) == online);
    CHECK(advance(online, {1.5, 2}) == 0 && advance(0, {40}) == 0);
    CHECK(advance(10, {std::numeric_limits<double>::max(), 2}) == 0);

    const Cycle rebuilt(10);
    CHECK(rebuilt.valid(offline) && advance(offline, {1000}) == 0);
    CHECK(!plant.after_harvest(offline));
    CHECK(plant.after_harvest(0) == 10 && mineral.after_harvest(0) == 60);
    const auto regrowth = plant.after_harvest(0, 2);
    CHECK(regrowth == 3 && plant.progress(*regrowth).stage == 2);
    CHECK(!plant.after_harvest(*regrowth) && advance(*regrowth, {3}) == 0);
    CHECK(rejected([&] { (void)plant.after_harvest(0, 3); }));
    CHECK(!plant.valid(11) && mineral.valid(11));
    CHECK(rejected([&] { (void)plant.progress(11); }));
    // 缩短周期只影响下一次再生，上一轮倒计时不能提前结束。
    CHECK(!plant.after_harvest(11));
    CHECK(plant.after_harvest(advance(11, {11})) == 10);

    Cycle tuned(10, stages);
    const auto original = tuned.config();
    auto changed = original;
    changed.duration_s = 5;
    changed.stage_starts_s = {2};
    double remaining[] = {10, 6, 0};
    CHECK(tuned.validate_config(changed, remaining) && tuned.config() == original);
    CHECK(tuned.apply_config(changed, remaining) && tuned.config() == changed);
    CHECK(remaining[0] == 5 && remaining[1] == 3 && remaining[2] == 0);
    CHECK(tuned.progress(remaining[1]).stage == 1 && tuned.progress(remaining[2]).mature);
    CHECK(tuned.after_harvest(0, 1) == 3);
    CHECK(tuned.apply_config({5, {4}}) && tuned.progress(remaining[1]).stage == 0);

    const auto before = tuned.config();
    const CycleConfig invalid_rules[] = {{0, {}}, {5, {1, 1}}, {5, {1e-20}}, {4, {4}}};
    for (const auto& rules : invalid_rules) {
        CHECK(!tuned.validate_config(rules) && !tuned.apply_config(rules, remaining));
        CHECK(tuned.config() == before && remaining[0] == 5 && remaining[1] == 3);
    }
    remaining[2] = 6;
    CHECK(!tuned.validate_config(original, remaining) && !tuned.apply_config(original, remaining));
    CHECK(tuned.config() == before && remaining[0] == 5 && remaining[1] == 3 && remaining[2] == 6);
    remaining[2] = std::numeric_limits<double>::denorm_min();
    CHECK(tuned.apply_config({2, {}}, remaining) && !tuned.progress(remaining[2]).mature);
    Cycle short_cycle(.5);
    double halfway[] = {.25};
    CHECK(short_cycle.apply_config({std::numeric_limits<double>::max(), {}}, halfway));
    CHECK(short_cycle.progress(halfway[0]).fraction == .5);
    CHECK(short_cycle.apply_config({.5, {}}, halfway) && halfway[0] == .25);

    CHECK(rejected([] { (void)Cycle(0); }));
    for (double bad : {-1., std::numeric_limits<double>::infinity(), std::numeric_limits<double>::quiet_NaN()}) {
        CHECK(!plant.valid(bad));
        CHECK(rejected([&] { (void)plant.after_harvest(bad); }));
        CHECK(rejected([&] { (void)Cycle(bad); }));
        CHECK(rejected([&] { (void)advance(bad, {1}); }));
        CHECK(rejected([&] { (void)advance_segments(bad, {}); }));
        CHECK(rejected([&] { (void)advance(1, {bad}); }));
        CHECK(rejected([&] { (void)advance(1, {1, bad}); }));
        const Interval invalid[] = {{20}, {1, bad}};
        CHECK(rejected([&] { (void)advance_segments(online, invalid); }));
        CHECK(online == 3);
    }
    const double invalid[][2] = {{0, 2}, {2, 2}, {4, 3}, {2, 10}, {1e-20, 2},
                                 {1, std::numeric_limits<double>::quiet_NaN()}};
    for (const auto& starts : invalid) CHECK(rejected([&] { (void)Cycle(10, starts); }));
}
