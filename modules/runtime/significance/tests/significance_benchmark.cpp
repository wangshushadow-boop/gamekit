#include "gamekit/significance/significance.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <iostream>
#include <vector>

int main() {
    using namespace gamekit::significance;
    using Clock = std::chrono::steady_clock;
    const DistanceBands bands(10, 30, 2);
    const UpdateRates rates{60, 20, 5};
    constexpr std::size_t count = 10000;
    std::vector<Level> previous(count, Level::minimal);
    std::vector<std::array<double, 4>> distances(count);
    for (std::size_t i = 0; i < count; ++i) {
        for (std::size_t j = 0; j < distances[i].size(); ++j) {
            distances[i][j] = static_cast<double>((i * 37 + j * 101) % 400);
        }
    }

    std::array<double, 100> samples{};
    std::uint64_t checksum = 0;
    for (std::size_t round = 0; round < samples.size(); ++round) {
        const auto begin = Clock::now();
        for (std::size_t i = 0; i < count; ++i) {
            ObserverDistances observers;
            for (double distance : distances[(i + round) % count]) observers.observe(distance);
            previous[i] = bands.classify(observers.nearest(), previous[i], i % 100 == 0);
            checksum += rates.recommended_hz(previous[i]);
        }
        samples[round] = std::chrono::duration<double, std::micro>(Clock::now() - begin).count();
    }
    std::sort(samples.begin(), samples.end());
    std::cout << "objects=" << count << " observers=4 rounds=" << samples.size()
              << " checksum=" << checksum << " batch_us_p50=" << samples[49]
              << " p95=" << samples[94] << " p99=" << samples[98] << '\n';
    return checksum > count * samples.size() * rates.minimal_hz &&
           checksum < count * samples.size() * rates.full_hz ? 0 : 1;
}
