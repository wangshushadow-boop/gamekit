#include "gamekit/construction/construction.hpp"
#include <iostream>

int main() {
    using namespace gamekit::construction;
    Structure house;
    if (!house.add_foundation(1, {}, {{7, {0, 1, 0}}})) return 1;
    const Connection wall{1, 0, 7};
    const Position proposed{0.1, 1, 0};
    const auto joint = house.snap(wall, proposed, 0.2);
    if (!joint || !house.connect(2, wall, proposed, 0.2, {{8, {0, 3, 0}}})) return 1;
    if (!house.connect(3, {2, 0, 8}, {0, 4, 0}, 0) || house.remove(2)) return 1;
    std::cout << "wall at (" << joint->x << ", " << joint->y << ", " << joint->z
              << ") supports roof. Remove roof first.\n";
    return house.remove(3) && house.remove(2) && house.remove(1) ? 0 : 1;
}
