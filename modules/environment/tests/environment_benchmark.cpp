#include "gamekit/environment/environment.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <iostream>

int main() {
    using namespace gamekit::environment;
    std::array<Interval, 10000> intervals{};
    constexpr std::array<Interval, 4> pattern{{{-5, 2}, {10, 1}, {35, 0.5}, {20, 0}}};
    for (std::size_t i = 0; i < intervals.size(); ++i) intervals[i] = pattern[i % pattern.size()];

    std::array<double, 100> samples{};
    for (auto& sample : samples) {
        const auto start = std::chrono::steady_clock::now();
        const auto result = calculate_exposure({0, 30}, intervals);
        sample = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        if (result != Exposure{25000, 6250}) return 1;
    }
    std::sort(samples.begin(), samples.end());
    std::cout << "intervals_per_round=" << intervals.size() << " rounds=" << samples.size()
              << " p50_ms=" << samples[49] << " p95_ms=" << samples[94] << " p99_ms=" << samples[98] << '\n';
}
