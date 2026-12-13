#include "gamekit/objective/contribution.hpp"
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
    if (completed != count * 2 || repeated != count * (rounds - 16)) return 1;

    ContributionLedger ledger(1, 1);
    constexpr unsigned deliveries = 10;
    const auto ledger_start = std::chrono::steady_clock::now();
    for (unsigned id = 1; id <= deliveries; ++id) {
        for (unsigned player = 1; player <= count; ++player) {
            const Contribution fact{1, 1, player, 1, id, 3};
            if (ledger.record(fact) != ContributionResult::recorded ||
                ledger.record(fact) != ContributionResult::duplicate) return 1;
        }
    }
    const auto ledger_elapsed = std::chrono::steady_clock::now() - ledger_start;
    for (unsigned player = 1; player <= count; ++player) {
        if (ledger.total(player, 1) != deliveries * 3) return 1;
    }
    std::cout << "participants=" << count << " contributions=" << count * deliveries
              << " retries=" << count * deliveries << " ms=" << Milliseconds(ledger_elapsed).count() << '\n';
}
