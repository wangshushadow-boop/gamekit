#include "gamekit/status_effect/status_effect.hpp"
#include <chrono>
#include <iostream>

int main() {
    using namespace gamekit::status_effect;
    std::vector<EffectSet> actors(10000);
    for (auto& effects : actors) {
        if (!effects.apply({1, 0, 1, 1}) || !effects.apply({2, 3, 0, 2})) return 1;
    }
    Events events;
    std::size_t total = 0;
    const auto start = std::chrono::steady_clock::now();
    for (int step = 0; step < 500; ++step) {
        for (auto& effects : actors) {
            events.clear();
            if (!effects.advance(.02, &events)) return 1;
            total += events.size();
        }
    }
    const auto elapsed = std::chrono::steady_clock::now() - start;
    std::cout << "actors=" << actors.size() << " steps=500 events=" << total
              << " ms=" << std::chrono::duration<double, std::milli>(elapsed).count() << '\n';
    return total == 11 * actors.size() ? 0 : 1;
}
