#include "gamekit/contract/contract.hpp"
#include <iostream>

int main() {
    using namespace gamekit::contract;
    Contract order({1, 10, 20, 5, 0, 8});
    if (order.deliver(20, 101, 2) != DeliveryResult::accepted ||
        order.advance(7) != AdvanceResult::accepted ||
        order.deliver(20, 101, 2) != DeliveryResult::duplicate ||
        order.deliver(20, 102, 3) != DeliveryResult::fulfilled) return 1;
    std::cout << "fulfilled, delivered=" << order.delivered() << '\n';

    Contract late({2, 10, 20, 5, 0, 8});
    if (late.advance(8) != AdvanceResult::breached ||
        late.deliver(20, 103, 5) != DeliveryResult::rejected) return 1;
    std::cout << "breached, delivered=" << late.delivered() << '\n';
}
