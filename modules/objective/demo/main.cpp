#include "gamekit/objective/objective.hpp"
#include <iostream>

int main() {
    using namespace gamekit::objective;
    constexpr auto lake = 1u, ridge = 4u;
    Counter visits(3);
    Discovery places(lake | ridge);
    for (auto place : {lake, lake, ridge}) {
        visits.add();
        if (places.discover(place) == Update::completed)
            std::cout << "All places discovered on visit " << visits.current() << '\n';
    }
    Discovery loaded(lake | ridge);
    if (!loaded.restore(places.capture())) return 1;
    std::cout << "Places: " << loaded.current() << '/' << loaded.target() << '\n';
    return visits.complete() && loaded.complete() ? 0 : 1;
}
