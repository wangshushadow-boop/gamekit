#include "gamekit/population/population.hpp"
#include <iostream>

int main() {
    using namespace gamekit::population;
    Population town;
    if (!town.move_in(12) || !town.apply_config({1, 8}) || !town.apply_config({2, 6})) return 1;
    if (!town.assign(1, 8) || town.assign(2, 5) || !town.assign(2, 4)) return 1;
    if (!town.unassign(1, 3) || !town.move_out(2)) return 1;
    const auto totals = town.stats();
    std::cout << "residents=" << totals.residents << " employed=" << totals.employed
              << " unemployed=" << totals.unemployed << '\n';
    return totals == PopulationStats{12, 2, 10, 9, 1} ? 0 : 1;
}
