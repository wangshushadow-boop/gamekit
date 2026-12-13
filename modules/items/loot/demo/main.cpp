#include "gamekit/loot/loot.hpp"
#include <iostream>

int main() {
    using namespace gamekit::loot;
    Table table;
    table.guaranteed = {{1, 2, 2}};
    table.independent = {{{2}, .5}};
    table.groups = {{{{3}, 3}, {{4, 1, 3}, 1}}};
    const double samples[] = {.25, .75, .5};
    const auto drops = roll(table, samples);
    if (!drops) return 1;
    for (const auto& [id, count] : *drops)
        std::cout << "id=" << id << " count=" << count << '\n';
    return *drops == Drops{{1, 2}, {2, 1}, {4, 2}} ? 0 : 1;
}
