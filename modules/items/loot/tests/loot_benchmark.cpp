#include "gamekit/loot/loot.hpp"
#include <chrono>
#include <iostream>

int main() {
    using namespace gamekit::loot;
    constexpr std::uint32_t rounds = 10000, batches = 100;
    Table table;
    table.guaranteed = {{1, 1, 4}};
    table.independent = {{{2}, .5}};
    table.groups = {{{{3}, 3}, {{4}, 1}}};
    std::vector<double> samples(rounds * 3);
    for (std::size_t i = 0; i < samples.size(); ++i)
        samples[i] = static_cast<double>(i % 4) / 4.;
    const Drops expected{{1, rounds * 5 / 2}, {2, rounds / 2}, {3, rounds * 3 / 4}, {4, rounds / 4}};
    const auto start = std::chrono::steady_clock::now();
    for (std::uint32_t batch = 0; batch < batches; ++batch) {
        if (roll(table, samples, rounds) != expected) return 1;
    }
    const auto elapsed = std::chrono::steady_clock::now() - start;
    std::cout << "batches=" << batches << " rounds_per_batch=" << rounds
              << " ms=" << std::chrono::duration<double, std::milli>(elapsed).count() << '\n';
}
