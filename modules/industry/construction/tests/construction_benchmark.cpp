#include "gamekit/construction/construction.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <iostream>

int main() {
    using namespace gamekit::construction;
    constexpr PartId count = 10000;
    Structure structure;
    if (!structure.apply_config({0.2})) return 1;
    std::vector<PartId> alternate;
    for (PartId id = 1; id <= count; ++id) {
        if (!structure.add_foundation(id, {double(id), 0, 0}, {{1, {0, 2, 0}}})) return 1;
        alternate.push_back(id + count);
    }

    std::array<double, 100> samples{};
    for (auto& ms : samples) {
        for (PartId id = 1; id <= count; ++id) {
            if (!structure.add_foundation(id + count, {double(id), 0, 4}, {{1, {0, 2, 0}}})) return 1;
            const std::vector<Connection> ends{{id, 0, 1}, {id + count, 0, 1, {0, 0, 4}}};
            if (!structure.connect(id + 2 * count, ends, {double(id), 2, 0.1})) return 1;
        }
        const auto start = std::chrono::steady_clock::now();
        const auto plan = structure.preview_removal(alternate);
        if (!plan || plan->retained.size() != count || !structure.remove(*plan)) return 1;
        ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        const auto cleanup = structure.preview_removal(plan->retained);
        if (!cleanup || !structure.remove(*cleanup)) return 1;
    }
    std::sort(samples.begin(), samples.end());
    std::cout << "support_removal beams=" << count << " rounds=" << samples.size()
              << " p50_ms=" << samples[49] << " p95_ms=" << samples[94] << " p99_ms=" << samples[98] << '\n';
}
