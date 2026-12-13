#include "gamekit/quest/quest.hpp"
#include <chrono>
#include <iostream>
#include <vector>

int main() {
    using namespace gamekit::quest;
    constexpr unsigned count = 10000, rounds = 100;
    std::vector<Quest> quests(count, Quest(rounds, 2));
    const auto start = std::chrono::steady_clock::now();
    for (Tick round = 0; round < rounds; ++round) {
        const Tick now = round * 3;
        for (auto& quest : quests) {
            const auto attempt = quest.accept(now);
            if (!attempt || !quest.complete(*attempt, true, now + 1)) return 1;
            if (quest.complete(*attempt, true, now + 1) || quest.available(now + 2)) return 1;
        }
    }
    const auto elapsed = std::chrono::steady_clock::now() - start;
    std::uint64_t completed = 0;
    for (const auto& quest : quests) completed += quest.completions();
    std::cout << "quests=" << count << " completed=" << completed << " ms="
              << std::chrono::duration<double, std::milli>(elapsed).count() << '\n';
    return completed == count * rounds ? 0 : 1;
}
