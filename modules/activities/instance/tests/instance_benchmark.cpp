#include "gamekit/instance/instance.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <iostream>
#include <vector>

int main() {
    using namespace gamekit::instance;
    constexpr InstanceId count = 1000;
    std::vector<Challenge> challenges;
    challenges.reserve(count);
    for (InstanceId id = 1; id <= count; ++id) challenges.emplace_back(id, 2);

    std::array<double, 100> samples{};
    for (auto& sample : samples) {
        const auto start = std::chrono::steady_clock::now();
        for (auto& challenge : challenges) {
            const auto run = challenge.run();
            const PartyId party = run.instance;
            if (!challenge.admit(run, party, true) ||
                challenge.advance(run, party, 1) != AdvanceResult::progressed ||
                challenge.advance(run, party, 2) != AdvanceResult::completed ||
                !challenge.reset(run)) return 1;
        }
        sample = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    }
    for (const auto& challenge : challenges)
        if (challenge.run().generation != samples.size() + 1 || challenge.party() || challenge.cleared())
            return 1;
    std::sort(samples.begin(), samples.end());
    std::cout << "instances_per_round=" << count << " rounds=" << samples.size()
              << " p50_ms=" << samples[49] << " p95_ms=" << samples[94] << " p99_ms=" << samples[98] << '\n';
}
