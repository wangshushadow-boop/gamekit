#include "gamekit/territory/territory.hpp"
#include <iostream>

int main() {
    using namespace gamekit::territory;
    TerritoryManager world;
    if (!world.claim(10, 1) || !world.begin_contest(10, 2, 5)) return 1;
    if (world.advance_contest(10, 2, 4) != ContestResult::progressed || world.owner(10) != 1) return 1;
    std::cout << "owner=" << world.owner(10) << " progress=" << world.contest(10)->progress << '\n';
    if (world.advance_contest(10, 2, 1) != ContestResult::captured) return 1;
    std::cout << "new owner=" << world.owner(10) << '\n';
    return world.owner(10) == 2 && !world.contest(10) ? 0 : 1;
}
