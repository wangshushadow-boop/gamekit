#include "gamekit/objective/objective.hpp"
#include <initializer_list>
#include <iostream>

int main() {
    using namespace gamekit::objective;
    constexpr auto lake = 1u, ridge = 4u;
    Counter visits(3);
    Discovery places(lake | ridge);
    unsigned unlocked = 0;
    for (auto place : {lake, ridge, lake, ridge}) {
        if (visits.add() == Update::completed) {
            ++unlocked;
            std::cout << "Achievement unlocked: three visits\n";
        }
        if (places.discover(place) == Update::completed) {
            ++unlocked;
            std::cout << "Achievement unlocked: all places discovered\n";
        }
    }
    Discovery loaded(lake | ridge);
    if (!loaded.restore(places.capture()) || loaded.discover(ridge) != Update::unchanged) return 1;
    std::cout << "Places: " << loaded.current() << '/' << loaded.target() << '\n';
    return unlocked == 2 && visits.complete() && loaded.complete() ? 0 : 1;
}
