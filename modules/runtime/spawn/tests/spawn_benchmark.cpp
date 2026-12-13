#include "gamekit/spawn/spawn.hpp"
#include <chrono>
#include <iostream>

int main() {
    using namespace gamekit::spawn;
    constexpr std::uint32_t count = 10000, rounds = 100;
    std::vector<PointRule> points;
    points.reserve(count);
    for (PointId id = 1; id <= count; ++id) points.push_back({id, 2});
    SpawnPool pool(count, {{1, 1}, {2, 3}}, points);
    std::uint64_t first = 0;
    const auto start = std::chrono::steady_clock::now();
    for (Tick round = 0; round < rounds; ++round) {
        const Tick now = round * 3;
        for (PointId id = 1; id <= count; ++id) {
            const auto entry = pool.choose(static_cast<double>((round + id) % 4) / 4.);
            if (!entry || !pool.occupy(id, *entry, now)) return 1;
            first += *entry == 1;
        }
        if (pool.active() != count) return 1;
        for (PointId id = 1; id <= count; ++id)
            if (!pool.release(id, now + 1) || pool.available(id, now + 2)) return 1;
    }
    const auto elapsed = std::chrono::steady_clock::now() - start;
    std::cout << "points=" << count << " cycles=" << count * rounds << " first=" << first
              << " ms=" << std::chrono::duration<double, std::milli>(elapsed).count() << '\n';
    return !pool.active() && first == count * rounds / 4 ? 0 : 1;
}
