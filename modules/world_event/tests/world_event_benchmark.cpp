#include "gamekit/world_event/world_event.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <iostream>

int main() {
    using namespace gamekit::world_event;
    constexpr std::size_t count = 10000;
    std::array<double, 100> samples{};
    for (auto& sample : samples) {
        std::vector<WorldEvent> events;
        events.reserve(count);
        for (std::size_t i = 1; i <= count; ++i) events.emplace_back(Schedule{i, {10, 20, 30}, 40});

        const auto start = std::chrono::steady_clock::now();
        for (auto& event : events) {
            const auto changes = event.advance(40);
            const auto repeat = event.advance(40);
            if (!changes || changes->size() != 4 || changes->back().kind != TransitionKind::ended ||
                !repeat || !repeat->empty()) return 1;
        }
        sample = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    }
    std::sort(samples.begin(), samples.end());
    std::cout << "events_per_round=" << count << " rounds=" << samples.size()
              << " p50_ms=" << samples[49] << " p95_ms=" << samples[94] << " p99_ms=" << samples[98] << '\n';
}
