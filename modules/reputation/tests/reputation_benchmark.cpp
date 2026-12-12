#include "gamekit/reputation/reputation.hpp"
#include <chrono>
#include <iostream>
#include <vector>

int main() {
    using namespace gamekit::reputation;
    constexpr std::size_t count = 10000, rounds = 100;
    const Rules rules{-100, 100, {-50, 0, 50}};
    std::vector<Reputation> values(count, Reputation(rules, -100));
    std::size_t levels = 0;
    const auto start = std::chrono::steady_clock::now();
    for (std::size_t round = 0; round < rounds; ++round)
        for (auto& value : values)
            levels += value.adjust(round % 2 == 0 ? 250 : -250).level;
    const auto elapsed = std::chrono::steady_clock::now() - start;
    std::cout << "values=" << count << " changes=" << count * rounds << " levels=" << levels
              << " ms=" << std::chrono::duration<double, std::milli>(elapsed).count() << '\n';
    for (const auto& value : values)
        if (value.score() != rules.minimum) return 1;
    return levels == count * (rounds / 2) * rules.thresholds.size() ? 0 : 1;
}
