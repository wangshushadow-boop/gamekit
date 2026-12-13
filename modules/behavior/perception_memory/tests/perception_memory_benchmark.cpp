#include "gamekit/perception_memory/perception_memory.hpp"
#include <chrono>
#include <iostream>
#include <vector>

struct Point { int x, y; };

int main() {
    using namespace gamekit::perception_memory;
    constexpr int count = 10000, rounds = 100;
    std::vector<Memory<Point>> observers(count);
    std::uint64_t checksum = 0;
    const auto start = std::chrono::steady_clock::now();
    for (int round = 0; round < rounds; ++round) {
        const Tick now = round * 4;
        for (int i = 0; i < count; ++i) {
            if (!observers[i].observe(i + 1, {i, round}, now) || !observers[i].lose(now + 1)) return 1;
        }
        for (int i = 0; i < count; ++i) {
            Memory<Point> ally;
            if (!ally.observe(i + 1, {i + 1, round}, now + 2) || !observers[i].receive(ally, now + 2)) return 1;
            checksum += observers[i].clue().x;
        }
        for (auto& memory : observers) {
            if (!memory.forget_if_expired(now + 3, .04, .02) || memory.target()) return 1;
        }
    }
    const auto elapsed = std::chrono::steady_clock::now() - start;
    std::cout << "observers=" << count << " cycles=" << count * rounds << " checksum=" << checksum
              << " ms=" << std::chrono::duration<double, std::milli>(elapsed).count() << '\n';
    return checksum == std::uint64_t{count} * (count + 1) / 2 * rounds ? 0 : 1;
}
