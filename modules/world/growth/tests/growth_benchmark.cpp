#include "gamekit/growth/growth.hpp"
#include <chrono>
#include <iostream>
#include <vector>

int main() {
    using namespace gamekit::growth;
    constexpr double stages[] = {5, 15, 25};
    const Cycle cycle(30, stages);
    constexpr Interval offline[] = {{2}, {5, 0}, {8, 1.5}, {2, .5}};
    constexpr std::size_t count = 10'000, rounds = 100;
    std::vector<double> remaining(count);
    for (std::size_t i = 0; i < count; ++i) remaining[i] = 1. + static_cast<double>(i % 30);
    std::size_t harvested = 0, stage_sum = 0;
    const auto begin = std::chrono::steady_clock::now();
    for (std::size_t round = 0; round < rounds; ++round) {
        for (auto& seconds : remaining) {
            seconds = advance_segments(seconds, offline);
            const auto state = cycle.progress(seconds);
            stage_sum += state.stage;
            if (state.mature) {
                seconds = *cycle.after_harvest(seconds);
                ++harvested;
            }
        }
    }
    const auto elapsed = std::chrono::steady_clock::now() - begin;
    std::cout << "objects=" << count << " rounds=" << rounds << " harvested=" << harvested
              << " stage_sum=" << stage_sum << " ms="
              << std::chrono::duration<double, std::milli>(elapsed).count() << '\n';
    return harvested == count * rounds / 2 ? 0 : 1;
}
