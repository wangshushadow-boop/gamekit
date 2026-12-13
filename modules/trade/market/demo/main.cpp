#include "gamekit/market/market.hpp"
#include <iostream>

int main() {
    using namespace gamekit::market;
    OrderBook ore;
    const auto sell = ore.place(1, Side::sell, 8, 5);
    const auto buy = ore.place(2, Side::buy, 10, 3);
    if (!sell || !buy) return 1;

    // 示例用本地数值演示宿主确认交易。实际游戏由宿主统一提交账务和库存。
    std::int64_t budget = 20;
    std::int64_t received = 0;
    const auto settle = [&](const Trade& trade) {
        const auto cost = trade.unit_price * trade.quantity;
        if (budget < cost) return false;
        budget -= cost;
        received += trade.quantity;
        return true;
    };
    if (ore.match(settle) != MatchResult::rejected) return 1;
    budget += 10;
    if (ore.match(settle) != MatchResult::filled) return 1;
    const auto returned = ore.cancel(sell, 1);
    std::cout << "received=" << received << " budget=" << budget << " returned=" << returned << '\n';
    return received == 3 && budget == 6 && returned == 2 && !ore.order(buy) ? 0 : 1;
}
