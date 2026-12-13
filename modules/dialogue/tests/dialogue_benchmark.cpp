#include "gamekit/dialogue/dialogue.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <iostream>

int main() {
    using namespace gamekit::dialogue;
    constexpr int steps = 10000;
    const DialogueGraph graph({
        {1, {{10, 1, 7}, {11, 2, 8}}},
        {2, {{20, 1, 7}, {21, 2, 8}}},
    });
    std::array<double, 100> samples{};
    for (auto& sample : samples) {
        NodeId node = 1;
        const auto start = std::chrono::steady_clock::now();
        for (int i = 0; i < steps; ++i) {
            const ConditionId active[]{node == 1 ? 8u : 7u};
            const auto options = graph.options(node, active);
            if (options.status != Status::ready || options.choices.size() != 1) return 1;
            const auto next = graph.choose(node, options.choices.front(), active);
            if (!next || *next == node) return 1;
            node = *next;
        }
        sample = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        if (node != 1) return 1;
    }
    std::sort(samples.begin(), samples.end());
    std::cout << "steps_per_round=" << steps << " rounds=" << samples.size()
              << " p50_ms=" << samples[49] << " p95_ms=" << samples[94] << " p99_ms=" << samples[98] << '\n';
}
