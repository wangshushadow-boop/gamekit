#include "gamekit/destruction/destruction.hpp"
#include <iostream>

int main() {
    using namespace gamekit::destruction;
    DamageTracker wall;
    if (!wall.add(1, 3) || !wall.add(2, 5)) return 1;

    const PartId affected[]{1, 2};
    const auto failed = wall.apply_damage(affected, 3);
    if (!failed || *failed != std::vector<PartId>{1} || wall.durability(2) != 2) return 1;
    const auto repeated = wall.apply_damage(*failed, 3);
    if (!repeated || !repeated->empty()) return 1;
    std::cout << "remove=" << failed->front() << " remaining=" << *wall.durability(2)
              << " repeated=" << repeated->size() << '\n';
}
