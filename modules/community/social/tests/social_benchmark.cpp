#include "gamekit/social/social.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <iostream>

int main() {
    using namespace gamekit::social;
    using Clock = std::chrono::steady_clock;
    constexpr PlayerId pairs = 1000;
    SocialGraph graph;
    std::array<double, 100> samples{};
    for (auto& sample : samples) {
        const auto start = Clock::now();
        for (PlayerId id = 1; id <= pairs; ++id)
            if (!graph.request_friendship(id, id + pairs)) return 1;
        for (PlayerId id = 1; id <= pairs; ++id)
            if (!graph.accept_request(id + pairs, id) || !graph.are_friends(id, id + pairs)) return 1;
        for (PlayerId id = 1; id <= pairs; ++id)
            if (!graph.remove_friend(id, id + pairs)) return 1;
        sample = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
        if (graph.capture() != SocialSnapshot{}) return 1;
    }
    std::sort(samples.begin(), samples.end());
    std::cout << "pairs=" << pairs << " rounds=" << samples.size()
              << " p50_ms=" << samples[49] << " p95_ms=" << samples[94]
              << " p99_ms=" << samples[98] << '\n';
}
