#include "gamekit/construction/construction.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <iostream>

int main() {
    using namespace gamekit::construction;
    constexpr PartId count = 10000;
    Structure structure;
    for (PartId id = 1; id <= count; ++id)
        if (!structure.add_foundation(id, {double(id), 0, 0}, {{1, {0, 2, 0}}})) return 1;

    std::array<double, 100> samples{};
    for (auto& ms : samples) {
        const auto start = std::chrono::steady_clock::now();
        for (PartId id = 1; id <= count; ++id) {
            const Connection target{id, 0, 1};
            if (!structure.connect(id + count, target, {double(id), 2, 0.1}, 0.2) ||
                structure.support(id + count) != target) return 1;
        }
        for (PartId id = 1; id <= count; ++id)
            if (!structure.remove(id + count)) return 1;
        ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    }
    std::sort(samples.begin(), samples.end());
    std::cout << "foundations=" << count << " rounds=" << samples.size()
              << " p50_ms=" << samples[49] << " p95_ms=" << samples[94] << " p99_ms=" << samples[98] << '\n';
}
