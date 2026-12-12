#include "gamekit/interest/interest.hpp"

#include <iostream>

int main() {
    using namespace gamekit::interest;
    SubscriptionSet view;
    constexpr Rules rules{10, 20, 30, 35, 1, 2, 4, 2};
    Candidate rows[]{{1, 0}, {2, 30}, {3, 60, true}};
    for (Tick tick = 1; tick <= 4; ++tick) {
        if (tick == 2) rows[2].priority = false;
        if (tick == 3) rows[1].distance = 32;
        if (tick == 4) rows[1].distance = 36;
        const auto delta = view.select(rules, 1, tick, rows);
        std::cout << "tick=" << tick;
        for (auto id : delta.entered) std::cout << " enter=" << id;
        for (auto id : delta.left) std::cout << " leave=" << id;
        for (auto id : delta.updates) std::cout << " update=" << id;
        std::cout << '\n';
    }
    return view.members().size() == 1 && view.members().contains(1) ? 0 : 1;
}
