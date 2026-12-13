#include "gamekit/logistics/logistics.hpp"
#include <iostream>

int main() {
    using namespace gamekit::logistics;
    DeliverySchedule fleet(10);
    const auto first = fleet.schedule({1, 2, 6, 5});
    const auto second = fleet.schedule({1, 3, 4, 7});
    if (!first || !second || fleet.available() != 0) return 1;
    if (!fleet.cancel(*second) || fleet.available() != 4) return 1;
    const auto shipment = fleet.arrive(*first, 5);
    if (!shipment || fleet.arrive(*first, 5)) return 1;
    std::cout << "destination=" << shipment->destination << " load=" << shipment->load
              << " available=" << fleet.available() << '\n';
    return fleet.available() == 10 ? 0 : 1;
}
