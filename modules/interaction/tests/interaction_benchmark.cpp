#include "gamekit/interaction/interaction.hpp"
#include <chrono>
#include <iostream>
#include <vector>

int main() {
    using namespace gamekit::interaction;
    constexpr TargetId count = 1000, rounds = 1000;
    std::vector<Candidate> candidates;
    candidates.reserve(count);
    for (TargetId id = 1; id <= count; ++id) {
        candidates.push_back({.id = id, .distance = static_cast<double>(id % 20),
            .facing_cos = id % 3 ? .8 : -.5, .available = id % 5 != 0});
    }
    const Query query{.reach = 10, .min_facing_cos = 0};
    TargetId checksum = 0;
    const auto start = std::chrono::steady_clock::now();
    for (TargetId round = 0; round < rounds; ++round) {
        // 每轮改变优先级，两个可用候选轮流胜出。
        candidates[1].priority = static_cast<int>(round % 2);
        const auto selected = query.select(candidates);
        if (!selected) return 1;
        checksum += selected.id;
    }
    const auto elapsed = std::chrono::steady_clock::now() - start;
    std::cout << "candidates=" << count << " queries=" << rounds << " checksum=" << checksum
              << " ms=" << std::chrono::duration<double, std::milli>(elapsed).count() << '\n';
    return checksum == rounds / 2 * 3 ? 0 : 1;
}
