#include "gamekit/territory/territory.hpp"
#include <chrono>
#include <iostream>

int main() {
    using namespace gamekit::territory;
    constexpr TerritoryId count = 10000;
    constexpr int rounds = 20;
    TerritoryManager world;
    for (TerritoryId id = 1; id <= count; ++id)
        if (!world.claim(id, 1)) return 1;

    const auto start = std::chrono::steady_clock::now();
    for (int round = 0; round < rounds; ++round) {
        const OwnerId challenger = round % 2 ? 1 : 2;
        for (TerritoryId id = 1; id <= count; ++id) {
            if (!world.begin_contest(id, challenger, 5) ||
                world.advance_contest(id, challenger, 4) != ContestResult::progressed) return 1;
        }
        for (TerritoryId id = 1; id <= count; ++id) {
            if (world.advance_contest(id, challenger, 1) != ContestResult::captured ||
                world.owner(id) != challenger) return 1;
        }
        if (world.owned_count(challenger) != count) return 1;
    }
    const auto elapsed = std::chrono::steady_clock::now() - start;
    std::cout << "territories=" << count << " captures=" << rounds * count
              << " ms=" << std::chrono::duration<double, std::milli>(elapsed).count() << '\n';
}
