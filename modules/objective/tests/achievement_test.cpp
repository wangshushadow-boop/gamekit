#include "gamekit/objective/objective.hpp"
#include <initializer_list>
#include <iostream>

using namespace gamekit::objective;
#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << " " << #expr << '\n'; return 1; } } while (false)

int main() {
    constexpr auto lake = 1u, ridge = 4u;
    Counter visits(3), other_visits(3);
    Discovery places(lake | ridge), other_places(lake | ridge);
    unsigned visit_unlocks = 0, map_unlocks = 0;

    // 三次到访同一地点只解锁累计成就。
    for (unsigned i = 0; i < 3; ++i) {
        visit_unlocks += visits.add() == Update::completed;
        map_unlocks += places.discover(lake) == Update::completed;
    }
    CHECK(visit_unlocks == 1 && visits.complete());
    CHECK(map_unlocks == 0 && places.current() == 1);
    CHECK(other_visits.current() == 0 && other_places.current() == 0);

    // 读档保留已解锁的成就和仍在收集的地点。
    Counter loaded_visits(3);
    Discovery loaded_places(lake | ridge);
    CHECK(loaded_visits.restore(visits.capture()) && loaded_visits.complete());
    CHECK(loaded_places.restore(places.capture()) && loaded_places.contains(lake));
    CHECK(loaded_places.discover(2) == Update::invalid);
    for (auto place : {lake, ridge, ridge}) {
        visit_unlocks += loaded_visits.add() == Update::completed;
        map_unlocks += loaded_places.discover(place) == Update::completed;
    }
    CHECK(visit_unlocks == 1 && map_unlocks == 1 && loaded_places.complete());
    CHECK(places.restore(loaded_places.capture()) && places.complete());
    CHECK(places.discover(ridge) == Update::unchanged);

    CHECK(other_visits.add(3) == Update::completed);
    CHECK(other_places.discover(ridge) == Update::advanced);
    CHECK(other_places.discover(lake) == Update::completed);
}
