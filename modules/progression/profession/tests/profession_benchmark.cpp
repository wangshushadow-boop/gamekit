#include "gamekit/profession/profession.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <iostream>

int main() {
    using namespace gamekit::profession;
    using Clock = std::chrono::steady_clock;
    std::vector<Definition> definitions;
    for (ProfessionId id = 1; id <= 10; ++id) definitions.push_back({id, {25, 50, 75, 100}});
    std::vector<ProfessionSet> players(1000, ProfessionSet(definitions));
    for (auto& player : players)
        for (const auto& definition : definitions)
            if (!player.learn(definition.id)) return 1;

    std::array<double, 100> samples{};
    for (std::size_t i = 0; i < samples.size(); ++i) {
        std::size_t levels = 0;
        const auto start = Clock::now();
        for (auto& player : players) {
            for (const auto& definition : definitions) {
                if (!player.practice(definition.id, 1)) return 1;
                const auto progress = player.progress(definition.id);
                if (!progress) return 1;
                levels += progress->level;
            }
        }
        samples[i] = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
        if (levels != players.size() * definitions.size() * ((i + 1) / 25)) return 1;
    }
    std::sort(samples.begin(), samples.end());
    std::cout << "players=1000 professions=10 rounds=100 p50_ms=" << samples[49]
              << " p95_ms=" << samples[94] << " p99_ms=" << samples[98] << '\n';
}
