#include "gamekit/objective/objective.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <iostream>
#include <vector>

int main() {
    using namespace gamekit::objective;
    constexpr unsigned count = 10000, rounds = 100;
    std::vector<Counter> visits(count, Counter(rounds));
    std::vector<Discovery> places(count, Discovery(0xffff));
    std::array<double, rounds> samples{};
    unsigned completed = 0, repeated = 0;
    using Milliseconds = std::chrono::duration<double, std::milli>;
    const auto start = std::chrono::steady_clock::now();
    for (unsigned round = 0; round < rounds; ++round) {
        const auto round_start = std::chrono::steady_clock::now();
        for (unsigned i = 0; i < count; ++i) {
            completed += visits[i].add() == Update::completed;
            const auto result = places[i].discover(1u << ((i + round) % 16));
            completed += result == Update::completed;
            repeated += result == Update::unchanged;
        }
        samples[round] = Milliseconds(std::chrono::steady_clock::now() - round_start).count();
    }
    const auto elapsed = std::chrono::steady_clock::now() - start;
    std::sort(samples.begin(), samples.end());
    std::cout << "events=" << count * rounds << " completed=" << completed
              << " repeated=" << repeated << " ms=" << Milliseconds(elapsed).count()
              << " rounds=" << rounds << " p50_ms=" << samples[49]
              << " p95_ms=" << samples[94] << " p99_ms=" << samples[98] << '\n';
    return completed == count * 2 && repeated == count * (rounds - 16) ? 0 : 1;
}
