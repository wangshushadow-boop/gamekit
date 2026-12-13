#include "gamekit/action/action.hpp"
#include <chrono>
#include <iostream>
#include <vector>

using namespace gamekit::action;

int main() {
    std::vector<ActionGroups<unsigned, 2>> actors(10000);
    auto config = actors.front().config();
    if (!config.exclude(0, 1)) return 1;
    for (auto& actions : actors)
        if (!actions.apply_config(config)) return 1;

    const auto start = std::chrono::steady_clock::now();
    std::uint64_t completed = 0;
    for (unsigned n = 0; n < 100; ++n) {
        for (auto& actions : actors) {
            if (!actions.start(0, 1, .1, {}, 0) || actions.start(1, 2, .1, {}, 0) ||
                !actions.offer(0, n, 1)) return 1;
            for (int j = 0; j < 5; ++j) actions.advance(0, .02);
            if (!actions.finish(0) || actions.take(0) != n) return 1;
            ++completed;
        }
    }
    const auto elapsed = std::chrono::steady_clock::now() - start;
    std::cout << "actions=" << completed << " ms=" << std::chrono::duration<double, std::milli>(elapsed).count() << '\n';
}
