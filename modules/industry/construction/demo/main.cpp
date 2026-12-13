#include "gamekit/construction/construction.hpp"
#include <iostream>

int main() {
    using namespace gamekit::construction;
    Structure house;
    if (!house.apply_config({0.15})) return 1;
    if (!house.add_foundation(1, {}, {{7, {0, 1, 0}}}) ||
        !house.add_foundation(2, {4, 0, 0}, {{7, {0, 1, 0}}})) return 1;
    const std::vector<Connection> ends{{1, 0, 7, {-2, 0, 0}}, {2, 0, 7, {2, 0, 0}}};
    const Position proposed{2.1, 1, 0};
    const auto center = house.snap(ends, proposed);
    if (!center || !house.connect(3, ends, proposed, {{8, {0, 1, 0}}})) return 1;
    if (!house.connect(4, {{3, 0, 8}}, {2, 2, 0})) return 1;
    std::cout << "Beam at (" << center->x << ", " << center->y << ", " << center->z << ") supports roof.\n";

    const auto first = house.preview_removal({1});
    if (!first || !first->unsupported.empty() || !house.remove(*first)) return 1;
    std::cout << "Beam stays on " << house.supports(3).size() << " support.\n";
    const auto last = house.preview_removal({2});
    if (!last || last->unsupported.size() != 2) return 1;
    std::cout << "Removing the last support also removes beam and roof.\n";
    return house.remove(*last) && house.capture().empty() ? 0 : 1;
}
