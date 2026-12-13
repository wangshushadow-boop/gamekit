#include "gamekit/needs/needs.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <iostream>

int main() {
    using namespace gamekit::needs;
    using Clock = std::chrono::steady_clock;
    std::array<std::int32_t, 10000> values;
    values.fill(50);
    std::array<double, 100> samples;
    for (auto& ms : samples) {
        const auto start = Clock::now();
        for (std::size_t i = 0; i < values.size(); ++i) {
            const auto next = advance(values[i], {0, 100}, i % 2 ? 1 : -1, 1);
            if (!next) return 1;
            values[i] = *next;
        }
        ms = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
    }
    for (std::size_t i = 0; i < values.size(); ++i)
        if (values[i] != (i % 2 ? 100 : 0)) return 1;
    std::sort(samples.begin(), samples.end());
    std::cout << "needs=" << values.size() << " rounds=" << samples.size()
              << " p50_ms=" << samples[49] << " p95_ms=" << samples[94]
              << " p99_ms=" << samples[98] << '\n';
}
