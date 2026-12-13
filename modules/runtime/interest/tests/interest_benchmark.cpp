#include "gamekit/interest/interest.hpp"

#include <chrono>
#include <iostream>

int main() {
    using namespace gamekit::interest;
    constexpr Rules rules{10, 20, 30, 35, 2, 5, 10, 64};
    constexpr Tick rounds = 100;
    for (std::size_t count : {128, 512, 2048}) {
        std::vector<Candidate> rows;
        for (EntityId id = 1; id <= count; ++id)
            rows.push_back({id, static_cast<double>(id % 30), id % 32 == 0});
        SubscriptionSet view;
        std::size_t entered = 0, updates = 0;
        const auto start = std::chrono::steady_clock::now();
        for (Tick step = 1; step <= rounds; ++step) {
            const auto delta = view.select(rules, 1, 2 * step, rows);
            if (delta.updates.empty() || delta.updates.front() != 1 ||
                delta.updates.size() > rules.budget || !delta.left.empty()) return 1;
            entered += delta.entered.size();
            updates += delta.updates.size();
        }
        const auto elapsed = std::chrono::steady_clock::now() - start;
        if (entered != count || view.members().size() != count) return 1;
        std::cout << "candidates=" << count << " rounds=" << rounds << " updates=" << updates
                  << " ms=" << std::chrono::duration<double, std::milli>(elapsed).count() << '\n';
    }
}
