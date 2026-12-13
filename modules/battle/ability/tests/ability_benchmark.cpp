#include "gamekit/ability/ability.hpp"
#include <chrono>
#include <iostream>

int main() {
    using namespace gamekit::ability;
    const AbilityDefinition d{"blink", {{"mana", 5}}, 1, 2, 0.25, 7, 0.5, 2, 1};
    std::vector<AbilitySet> actors(10000);
    for (auto& a : actors) if (!a.grant({d, 1})) return 1;
    const Resource budget[]{{"mana", 10}};
    const ActivationContext context{1, budget, 1};
    std::size_t committed = 0;
    const auto start = std::chrono::steady_clock::now();
    for (int frame = 0; frame < 100; ++frame) {
        for (auto& a : actors) {
            if (!a.advance(0.125)) return 1;
            const auto plan = a.prepare_activate("blink", context);
            if (!plan) continue;
            if (a.commit(plan) != Error::none) return 1;
            ++committed;
        }
    }
    const auto elapsed = std::chrono::steady_clock::now() - start;
    std::cout << "actors=" << actors.size() << " frames=100 commits=" << committed
              << " ms=" << std::chrono::duration<double, std::milli>(elapsed).count() << '\n';
    return committed ? 0 : 1;
}
