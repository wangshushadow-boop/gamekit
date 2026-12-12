#include "gamekit/faction/faction.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <iostream>

int main() {
    using namespace gamekit::faction;
    using Clock = std::chrono::steady_clock;
    constexpr std::size_t count = 100;
    std::vector<std::string> ids;
    std::vector<RelationRule> rules;
    for (std::size_t i = 0; i < count; ++i) ids.push_back("team_" + std::to_string(i));
    for (std::size_t i = 0; i < count; ++i) {
        rules.push_back({ids[i], ids[(i + 1) % count], Relation::hostile, Direction::both});
        rules.push_back({ids[i], ids[(i + 2) % count], Relation::friendly});
    }
    const FactionRelations factions(ids, rules);
    std::array<double, 100> samples{};
    std::size_t friendly = 0, hostile = 0;
    for (auto& sample : samples) {
        const auto begin = Clock::now();
        for (const auto& source : ids) {
            for (const auto& target : ids) {
                const auto relation = factions.relation(source, target);
                friendly += relation == Relation::friendly;
                hostile += relation == Relation::hostile;
            }
        }
        sample = std::chrono::duration<double, std::micro>(Clock::now() - begin).count();
    }
    std::sort(samples.begin(), samples.end());
    std::cout << "factions=" << count << " queries_per_round=" << count * count
              << " rounds=" << samples.size() << " friendly=" << friendly << " hostile=" << hostile
              << " batch_us_p50=" << samples[49] << " p95=" << samples[94] << " p99=" << samples[98] << '\n';
    // 每个来源包含自身和一个单向友方，另有两个双向敌对邻居。
    const auto expected = 2 * count * samples.size();
    return friendly == expected && hostile == expected ? 0 : 1;
}
