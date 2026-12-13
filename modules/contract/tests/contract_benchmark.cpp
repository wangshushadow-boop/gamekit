#include "gamekit/contract/contract.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <iostream>

int main() {
    using namespace gamekit::contract;
    using Clock = std::chrono::steady_clock;
    constexpr ContractId count = 1000;
    std::array<double, 100> samples{};
    for (auto& ms : samples) {
        const auto start = Clock::now();
        for (ContractId id = 1; id <= count; ++id) {
            Contract order({id, 1, 2, 5, 0, 8});
            if (order.deliver(2, 1, 2) != DeliveryResult::accepted ||
                order.deliver(2, 1, 2) != DeliveryResult::duplicate) return 1;
            if (id % 2 == 0) {
                if (order.advance(7) != AdvanceResult::accepted ||
                    order.deliver(2, 2, 3) != DeliveryResult::fulfilled ||
                    order.delivered() != 5) return 1;
            } else if (order.advance(8) != AdvanceResult::breached || order.delivered() != 2) return 1;
        }
        ms = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
    }
    std::sort(samples.begin(), samples.end());
    std::cout << "rounds=" << samples.size() << " contracts=" << count
              << " p50_ms=" << samples[49] << " p95_ms=" << samples[94]
              << " p99_ms=" << samples[98] << '\n';
}
