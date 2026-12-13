#include "gamekit/market/market.hpp"
#include <algorithm>
#include <limits>
#include <span>
#include <utility>

namespace gamekit::market {
namespace {

bool valid(const Order& order, std::span<const Order> earlier) {
    if (!order.owner || (order.side != Side::buy && order.side != Side::sell)
        || order.unit_price <= 0 || order.remaining <= 0
        || order.remaining > std::numeric_limits<std::int64_t>::max() / order.unit_price)
        return false;
    // 禁止同一所有者的买卖委托互相成交。
    for (const auto& other : earlier) {
        if (other.owner != order.owner || other.side == order.side) continue;
        if (order.side == Side::buy ? order.unit_price >= other.unit_price
                                    : order.unit_price <= other.unit_price) return false;
    }
    return true;
}

} // namespace

OrderId OrderBook::place(OwnerId owner, Side side, std::int64_t unit_price, std::int64_t quantity) {
    if (settling_ || state_.last_id == std::numeric_limits<OrderId>::max()) return 0;
    const Order next{state_.last_id + 1, owner, side, unit_price, quantity};
    if (!valid(next, state_.orders)) return 0;
    state_.orders.push_back(next);
    state_.last_id = next.id;
    return next.id;
}

std::optional<Order> OrderBook::order(OrderId id) const noexcept {
    const auto it = std::ranges::lower_bound(state_.orders, id, {}, &Order::id);
    if (it == state_.orders.end() || it->id != id) return std::nullopt;
    return *it;
}

std::int64_t OrderBook::cancel(OrderId id, OwnerId owner) noexcept {
    if (settling_) return 0;
    const auto it = std::ranges::lower_bound(state_.orders, id, {}, &Order::id);
    if (it == state_.orders.end() || it->id != id || it->owner != owner) return 0;
    const auto quantity = it->remaining;
    state_.orders.erase(it);
    return quantity;
}

MatchResult OrderBook::match(const std::function<bool(const Trade&)>& settle) {
    if (settling_ || !settle) return MatchResult::rejected;
    Order* buy = nullptr;
    Order* sell = nullptr;
    // 按挂单顺序扫描，只有价格更优时才替换，同价保留先到者。
    for (auto& current : state_.orders) {
        if (current.side == Side::buy) {
            if (!buy || current.unit_price > buy->unit_price) buy = &current;
        } else if (!sell || current.unit_price < sell->unit_price) {
            sell = &current;
        }
    }
    if (!buy || !sell || buy->unit_price < sell->unit_price) return MatchResult::no_match;
    const Trade trade{buy->id, sell->id, buy->owner, sell->owner,
                      buy->id < sell->id ? buy->unit_price : sell->unit_price,
                      std::min(buy->remaining, sell->remaining)};

    // 回调失败或抛出异常时不修改余量，退出时解除写保护。
    struct Guard {
        bool& active;
        ~Guard() { active = false; }
    } guard{settling_};
    settling_ = true;
    if (!settle(trade)) return MatchResult::rejected;
    buy->remaining -= trade.quantity;
    sell->remaining -= trade.quantity;
    std::erase_if(state_.orders, [](const Order& order) { return order.remaining == 0; });
    return MatchResult::filled;
}

bool OrderBook::restore(MarketSnapshot snapshot) {
    if (settling_) return false;
    OrderId previous = 0;
    const std::span<const Order> orders = snapshot.orders;
    for (std::size_t i = 0; i < orders.size(); ++i) {
        const auto& current = orders[i];
        if (current.id <= previous || current.id > snapshot.last_id || !valid(current, orders.first(i)))
            return false;
        previous = current.id;
    }
    state_ = std::move(snapshot);
    return true;
}

} // namespace gamekit::market
