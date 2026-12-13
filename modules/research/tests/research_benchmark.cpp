#include "gamekit/research/research.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <iostream>
#include <utility>

int main() {
    using namespace gamekit::research;
    constexpr TechnologyId count = 1000;
    std::vector<Technology> rules{{1, 2}};
    for (TechnologyId id = 2; id <= count; ++id) rules.push_back({id, 2, {id - 1}});
    ResearchTree tree(std::move(rules));
    const auto initial = tree.capture();
    std::array<double, 100> samples{};
    for (auto& sample : samples) {
        if (!tree.restore(initial)) return 1;
        const auto start = std::chrono::steady_clock::now();
        for (TechnologyId id = 1; id <= count; ++id) {
            if (tree.advance(id, 1) != AdvanceResult::progressed) return 1;
            if (tree.advance(id, 1) != AdvanceResult::unlocked) return 1;
        }
        sample = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    }
    std::sort(samples.begin(), samples.end());
    std::cout << "technologies=" << count << " advances_per_round=" << 2 * count
              << " rounds=" << samples.size() << " p50_ms=" << samples[49]
              << " p95_ms=" << samples[94] << " p99_ms=" << samples[98] << '\n';
}
