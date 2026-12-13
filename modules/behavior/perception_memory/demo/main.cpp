#include "gamekit/perception_memory/perception_memory.hpp"
#include <iostream>

struct Point { int x, y; };

int main() {
    using gamekit::perception_memory::Memory;
    Memory<Point> scout, partner;
    if (!scout.observe(7, {3, 5}, 0) || !scout.lose(1)) return 1;
    if (!partner.observe(7, {4, 8}, 3) || !scout.receive(partner, 3)) return 1;
    std::cout << "target=" << scout.target() << " last_position=("
              << scout.clue().x << ", " << scout.clue().y << ")\n";
    if (scout.forget_if_expired(4, 2., .5)) return 1;
    return scout.forget_if_expired(5, 2., .5) && !scout.target() ? 0 : 1;
}
