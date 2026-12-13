#include "gamekit/terrain/terrain.hpp"
#include <iostream>

int main() {
    using namespace gamekit::terrain;
    Terrain grid;
    if (!grid.restore({3, 2, {10, 10, 10, 10, 10, 10}, {2}})) return 1;
    const Edit edits[] = {{{0, 0, 3, 2}, Cavity{2, 6}}, {{2, 1, 1, 1}, 2}};
    const auto changes = grid.apply(edits);
    if (!changes || changes->size() != 2) return 1;

    Terrain restored;
    if (!restored.restore(grid.capture())) return 1;
    const auto sample = restored.sample_layers(1.5, 0.5);
    if (!sample || sample->cavities != std::vector<Cavity>{{2, 6}}) return 1;
    std::cout << "road=" << sample->surface << " tunnel floor=" << sample->cavities.front().floor << '\n';
    return sample->surface == 10.5 ? 0 : 1;
}
