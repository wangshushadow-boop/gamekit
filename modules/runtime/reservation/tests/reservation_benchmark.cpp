#include "gamekit/reservation/reservation.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <iostream>

int main() {
    using namespace gamekit::reservation;
    constexpr std::uint32_t capacity = 1000;
    ReservationPool pool(1, capacity);
    std::array<double, 100> samples{};
    Tick now = 0;
    for (auto& sample : samples) {
        const auto start = std::chrono::steady_clock::now();
        for (HolderId id = 1; id <= capacity; ++id) {
            const auto ticket = pool.acquire(id, 1);
            if (!ticket || !pool.valid(*ticket) || (id % 2 == 0 && !pool.release(*ticket))) return 1;
        }
        if (pool.available() != capacity / 2 || !pool.advance(++now) || pool.available() != capacity) return 1;
        sample = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start).count();
    }
    std::sort(samples.begin(), samples.end());
    std::cout << "acquisitions_per_round=" << capacity << " rounds=" << samples.size()
              << " p50_us=" << samples[49] << " p95_us=" << samples[94] << " p99_us=" << samples[98] << '\n';
}
