#include "gamekit/terrain/terrain.hpp"
#include <iostream>

int main() {
    using namespace gamekit::terrain;
    Terrain grid;
    if (!grid.restore({3, 2, {10, 10, 10, 10, 10, 10}})) return 1;
    if (!grid.adjust({0, 0, 2, 2}, -4) || !grid.adjust({2, 1, 1, 1}, 2)) return 1;

    Terrain restored;
    if (!restored.restore(grid.capture())) return 1;
    const auto slope = restored.sample(1.5, 0.5);
    if (!slope || slope != grid.sample(1.5, 0.5)) return 1;
    std::cout << "slope height=" << *slope << '\n';
    return *slope == 8.5 ? 0 : 1;
}
