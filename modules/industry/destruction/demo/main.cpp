#include "gamekit/destruction/destruction.hpp"
#include <iostream>

int main() {
    using namespace gamekit::destruction;
    DamageTracker wall;
    if (!wall.add(1, 3) || !wall.add(2, 5)) return 1;

    const PartId affected[]{1, 2, 1};
    const DamageBatch batches[]{{affected, 2}, {affected, 1}};
    const auto failed = wall.apply_damage(batches);
    if (!failed || *failed != std::vector<PartId>{1} || wall.durability(2) != 2) return 1;
    const auto repaired = wall.repair(2, 10);
    if (wall.repair(1, 10) || repaired != 3 || wall.durability(2) != 5) return 1;
    std::cout << "remove=" << failed->front() << " remaining=" << *wall.durability(2)
              << " repaired=" << *repaired << '\n';
}
