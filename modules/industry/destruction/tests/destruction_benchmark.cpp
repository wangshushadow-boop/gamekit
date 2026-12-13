#include "gamekit/destruction/destruction.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <iostream>
#include <iterator>
#include <numeric>

int main() {
    using namespace gamekit::destruction;
    constexpr PartId count = 10000;
    constexpr int rounds = 100;
    DamageTracker wall;
    for (PartId id = 1; id <= count; ++id)
        if (!wall.add(id, rounds + 1)) return 1;

    std::array<PartId, 10> parts;
    const DamageBatch batches[]{{parts, 1}, {parts, 1}};
    std::size_t removed = 0;
    std::array<double, rounds> times{};
    for (int round = 1; round <= rounds; ++round) {
        const auto start = std::chrono::steady_clock::now();
        for (PartId id = 1; id <= count; id += parts.size()) {
            std::iota(parts.begin(), parts.end(), id);
            const auto failed = wall.apply_damage(batches);
            if (!failed || failed->size() != (round == rounds ? parts.size() : 0)) return 1;
            if (round != rounds)
                for (const auto part : parts)
                    if (wall.repair(part, 1) != 1) return 1;
            removed += failed->size();
        }
        times[round - 1] = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - start).count();
    }
    if (removed != count) return 1;
    std::sort(times.begin(), times.end());
    std::cout << "parts=" << count << " batches=" << count * rounds * std::size(batches) / parts.size()
              << " removed=" << removed << " rounds=" << rounds
              << " p50_ms=" << times[49] << " p95_ms=" << times[94] << " p99_ms=" << times[98] << '\n';
}
