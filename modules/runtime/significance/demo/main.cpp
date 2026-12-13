#include "gamekit/significance/significance.hpp"
#include <iostream>

int main() {
    using namespace gamekit::significance;
    const DistanceBands bands(10, 30, 2);
    const UpdateRates rates{60, 20, 5};
    Level previous = Level::minimal;
    for (double distance : {45., 28., 9., 11., 15., 31., 35.}) {
        ObserverDistances observers;
        observers.observe(50);
        observers.observe(distance);
        previous = bands.classify(observers.nearest(), previous);
        std::cout << "distance=" << observers.nearest()
                  << " update_hz=" << rates.recommended_hz(previous) << '\n';
    }
    const auto focused = bands.classify(45, previous, true);
    std::cout << "focused_hz=" << rates.recommended_hz(focused) << '\n';
    return previous == Level::minimal && focused == Level::full ? 0 : 1;
}
