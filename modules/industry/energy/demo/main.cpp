#include "gamekit/energy/energy.hpp"
#include <iostream>

int main() {
    using namespace gamekit::energy;
    constexpr Amount demands[] = {6, 4};
    Storage battery{0, 3};
    const auto day = allocate(15, battery, demands);
    if (!day || day->stored != 3 || day->curtailed != 2) return 1;

    battery.stored = day->stored;
    const auto night = allocate(5, battery, demands);
    if (!night || night->supplied != std::vector<Amount>({6, 2}) || night->stored != 0) return 1;
    std::cout << "day stored=" << day->stored << " curtailed=" << day->curtailed
              << "\nnight supplied=" << night->supplied[0] << ',' << night->supplied[1]
              << " stored=" << night->stored << '\n';
}
