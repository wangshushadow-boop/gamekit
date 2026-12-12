#include "gamekit/objective/objective.hpp"
#include <chrono>
#include <iostream>
#include <vector>

int main() {
    using namespace gamekit::objective;
    constexpr unsigned count = 10000, rounds = 100;
    std::vector<Counter> visits(count, Counter(rounds));
    std::vector<Discovery> places(count, Discovery(0xffff));
    unsigned completed = 0, repeated = 0;
    const auto start = std::chrono::steady_clock::now();
    for (unsigned round = 0; round < rounds; ++round) {
        for (unsigned i = 0; i < count; ++i) {
            completed += visits[i].add() == Update::completed;
            const auto result = places[i].discover(1u << ((i + round) % 16));
            completed += result == Update::completed;
            repeated += result == Update::unchanged;
        }
    }
    const auto elapsed = std::chrono::steady_clock::now() - start;
    std::cout << "events=" << count * rounds << " completed=" << completed
              << " repeated=" << repeated << " ms="
              << std::chrono::duration<double, std::milli>(elapsed).count() << '\n';
    return completed == count * 2 && repeated == count * (rounds - 16) ? 0 : 1;
}
