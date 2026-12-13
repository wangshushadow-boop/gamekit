#include "gamekit/population/population.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <iostream>

int main() {
    using namespace gamekit::population;
    using Clock = std::chrono::steady_clock;
    constexpr JobId jobs = 32;
    constexpr Count cycles = 10000;
    Population town;
    for (JobId id = 1; id <= jobs; ++id)
        if (!town.apply_config({id, 10})) return 1;

    std::array<double, 100> samples{};
    Count moved = 0;
    for (auto& elapsed : samples) {
        const auto start = Clock::now();
        for (Count i = 0; i < cycles; ++i) {
            const JobId id = 1 + i % jobs;
            if (!town.move_in(10) || !town.assign(id, 10) ||
                !town.unassign(id, 10) || !town.move_out(10)) return 1;
        }
        elapsed = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
        moved += cycles * 10;
        if (town.stats() != PopulationStats{moved, moved, 0, 0, 0}) return 1;
    }
    std::sort(samples.begin(), samples.end());
    std::cout << "rounds=" << samples.size() << " jobs=" << jobs << " cycles=" << cycles
              << " p50_ms=" << samples[49] << " p95_ms=" << samples[94]
              << " p99_ms=" << samples[98] << '\n';
}
