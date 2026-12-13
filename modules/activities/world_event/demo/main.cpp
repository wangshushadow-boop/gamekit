#include "gamekit/world_event/world_event.hpp"
#include <iostream>

int main() {
    using namespace gamekit::world_event;
    WorldEvent storm({7, {10, 20, 30}, 40});
    const auto changes = storm.advance(45);
    if (!changes || changes->size() != 4 || !storm.ended()) return 1;
    for (const auto& change : *changes) {
        std::cout << "tick=" << change.tick;
        if (change.kind == TransitionKind::ended) std::cout << " ended\n";
        else std::cout << " phase=" << change.phase << '\n';
    }
    const auto repeat = storm.advance(45);
    return repeat && repeat->empty() ? 0 : 1;
}
