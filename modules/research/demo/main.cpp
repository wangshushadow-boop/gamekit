#include "gamekit/research/research.hpp"

#include <iostream>

int main() {
    using namespace gamekit::research;
    ResearchTree tree({{1, 3}, {2, 5, {1}}});
    if (tree.advance(2, 1) != AdvanceResult::rejected) return 1;
    if (tree.advance(1, 3) != AdvanceResult::unlocked) return 1;
    if (tree.advance(2, 4) != AdvanceResult::progressed) return 1;
    const auto saved = tree.capture();
    ResearchTree resumed({{1, 3}, {2, 5, {1}}});
    if (!resumed.restore(saved) || resumed.advance(2, 1) != AdvanceResult::unlocked) return 1;
    std::cout << "Technology 2 unlocked after restoring progress.\n";
    return resumed.advance(2, 1) == AdvanceResult::rejected ? 0 : 1;
}
