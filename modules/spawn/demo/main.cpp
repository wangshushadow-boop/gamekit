#include "gamekit/spawn/spawn.hpp"
#include <iostream>

int main() {
    using namespace gamekit::spawn;
    constexpr EntryId berry = 1, herb = 2;
    constexpr PointId grove = 10, hill = 20;
    SpawnPool plants(1, {{berry, 3}, {herb, 1}}, {{grove, 5}, {hill, 2}});

    const auto entry = plants.choose(.8);
    if (entry != herb || !plants.occupy(grove, *entry, 0) || plants.available(hill, 0)) return 1;
    if (!plants.release(grove, 3) || !plants.available(hill, 3)) return 1;
    const auto saved = plants.capture();
    if (!plants.occupy(hill, berry, 4) || !plants.restore(saved)) return 1;
    if (plants.available(grove, 7) || !plants.occupy(grove, berry, 8)) return 1;
    std::cout << "grove refreshed at tick 8, active=" << plants.active() << '\n';
}
