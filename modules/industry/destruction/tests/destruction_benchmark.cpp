#include "gamekit/destruction/destruction.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <iostream>
#include <numeric>

int main() {
    using namespace gamekit::destruction;
    constexpr PartId count = 10000;
    constexpr int rounds = 100;
    DamageTracker wall;
    for (PartId id = 1; id <= count; ++id)
        if (!wall.add(id, rounds)) return 1;

    std::array<PartId, 10> batch;
    std::size_t removed = 0;
    std::array<double, rounds> times{};
    for (int round = 1; round <= rounds; ++round) {
        const auto start = std::chrono::steady_clock::now();
        for (PartId id = 1; id <= count; id += batch.size()) {
            std::iota(batch.begin(), batch.end(), id);
            const auto failed = wall.apply_damage(batch, 1);
            if (!failed || failed->size() != (round == rounds ? batch.size() : 0)) return 1;
            removed += failed->size();
        }
        times[round - 1] = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - start).count();
    }
    if (removed != count) return 1;
    std::sort(times.begin(), times.end());
    std::cout << "parts=" << count << " batches=" << count * rounds / batch.size()
              << " removed=" << removed << " rounds=" << rounds
              << " p50_ms=" << times[49] << " p95_ms=" << times[94] << " p99_ms=" << times[98] << '\n';
}
