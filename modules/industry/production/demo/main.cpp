#include "gamekit/production/production.hpp"
#include <iostream>

int main() {
    using namespace gamekit::production;
    const Recipe recipe{"weave", {{"reed", 3}}, {{"basket", 1}}, 3000};
    const auto plan = make_plan(recipe, 2, 1.5);
    if (!plan) return 1;

    ProductionQueue queue;
    const auto start = queue.prepare_start(1, plan.value, 1000, 2);
    unsigned reeds = 8, baskets = 0;
    if (!start || reeds < start.value.items().front().quantity) return 1;
    if (queue.commit(start.value) != Error::none) return 1;
    reeds -= start.value.items().front().quantity;

    // 宿主提供离线回来后的时间，无需为离线期间补跑模拟步。
    ProductionQueue restored;
    if (!restored.restore(queue.capture(), 2)) return 1;
    const auto claim = restored.prepare_claim(1, 1, 9000);
    if (!claim || restored.commit(claim.value) != Error::none) return 1;
    baskets += claim.value.items().front().quantity;
    std::cout << "reeds=" << reeds << " baskets=" << baskets << '\n';
    return reeds == 2 && baskets == 2 && !restored.size() ? 0 : 1;
}
