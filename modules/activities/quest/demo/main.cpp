#include "gamekit/quest/quest.hpp"
#include <iostream>

int main() {
    gamekit::quest::Quest delivery(2, 5);
    const auto first = delivery.accept(0);
    if (!first || delivery.complete(*first, false, 1)) return 1;
    if (!delivery.complete(*first, true, 3)) return 1;
    if (delivery.accept(7)) return 1;
    const auto next = delivery.accept(8);
    if (!next || delivery.complete(*first, true, 9)) return 1;
    if (!delivery.complete(*next, true, 9)) return 1;
    std::cout << "deliveries=" << delivery.completions() << '\n';
    return delivery.completions() == 2 && !delivery.available(14) ? 0 : 1;
}
