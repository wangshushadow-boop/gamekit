#include "gamekit/logistics/logistics.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <iostream>

int main() {
    using namespace gamekit::logistics;
    using Clock = std::chrono::steady_clock;
    constexpr DeliveryId count = 1000;
    std::array<double, 100> samples{};
    for (auto& ms : samples) {
        DeliverySchedule fleet(count * 2);
        const auto start = Clock::now();
        for (DeliveryId id = 1; id <= count; ++id)
            if (fleet.schedule({1, id + 1, 2, 5}) != id) return 1;
        if (fleet.available()) return 1;
        for (DeliveryId id = 1; id <= count; ++id) {
            if (id % 2 == 0) {
                if (!fleet.cancel(id)) return 1;
            } else if (!fleet.arrive(id, 5) || fleet.arrive(id, 5)) return 1;
        }
        ms = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
        if (fleet.available() != count * 2) return 1;
    }
    std::sort(samples.begin(), samples.end());
    std::cout << "rounds=" << samples.size() << " deliveries=" << count
              << " p50_ms=" << samples[49] << " p95_ms=" << samples[94]
              << " p99_ms=" << samples[98] << '\n';
}
