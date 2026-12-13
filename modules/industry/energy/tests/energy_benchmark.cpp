#include "gamekit/energy/energy.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <iostream>
#include <numeric>

int main() {
    using namespace gamekit::energy;
    const std::vector<Amount> demands(10000, 4);
    constexpr int steps = 1000;
    Storage battery{0, 3000};
    Amount total = 0;
    std::array<double, steps> times{};
    for (int step = 0; step < steps; ++step) {
        const auto start = std::chrono::steady_clock::now();
        const bool surplus = step % 2 == 0;
        const auto result = allocate(surplus ? 45000 : 35000, battery, demands);
        if (!result || result->supplied.size() != demands.size()) return 1;
        const auto& supplied = result->supplied;
        const Amount used = std::accumulate(supplied.begin(), supplied.end(), Amount{0});
        if (used != (surplus ? 40000 : 38000) || result->stored != (surplus ? 3000 : 0)
            || result->curtailed != (surplus ? 2000 : 0)) return 1;
        battery.stored = result->stored;
        total += used;
        times[step] = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - start).count();
    }
    std::sort(times.begin(), times.end());
    std::cout << "loads=" << demands.size() << " steps=" << steps << " supplied=" << total
              << " p50_ms=" << times[499] << " p95_ms=" << times[949] << " p99_ms=" << times[989] << '\n';
}
