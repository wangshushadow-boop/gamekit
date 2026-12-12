#include "gamekit/reputation/reputation.hpp"
#include <iostream>

int main() {
    using namespace gamekit::reputation;
    const Rules rules{-100, 100, {-20, 0, 50}};
    Reputation standing(rules, -30);
    const auto change = standing.adjust(40);
    std::cout << "score " << change.before << " -> " << change.after
              << ", level " << change.previous_level << " -> " << change.level << '\n';
    Reputation restored(rules);
    return restored.restore(standing.capture()) && restored.score() == 10 && restored.level() == 2 ? 0 : 1;
}
