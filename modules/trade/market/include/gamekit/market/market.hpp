#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

namespace gamekit::market {

using OrderId = std::uint64_t;
using OwnerId = std::uint64_t;

enum class Side { buy, sell };
enum class MatchResult { no_match, rejected, filled };

struct Order {
    OrderId id = 0;
    OwnerId owner = 0;
    Side side = Side::buy;
    std::int64_t unit_price = 0;
    std::int64_t remaining = 0;
    bool operator==(const Order&) const = default;
};

struct Trade {
    OrderId buy_order;
    OrderId sell_order;
    OwnerId buyer;
    OwnerId seller;
    std::int64_t unit_price;
    std::int64_t quantity;
    bool operator==(const Trade&) const = default;
};

struct MarketSnapshot {
    OrderId last_id = 0;
    std::vector<Order> orders;
    bool operator==(const MarketSnapshot&) const = default;
};

// 宿主按物品和币种分别建簿，串行调用。订单编号只在本簿内有效。
class OrderBook {
public:
    OrderBook() = default;
    OrderBook(const OrderBook&) = delete;
    OrderBook& operator=(const OrderBook&) = delete;

    [[nodiscard]] OrderId place(OwnerId owner, Side side, std::int64_t unit_price, std::int64_t quantity);
    [[nodiscard]] std::optional<Order> order(OrderId id) const noexcept;
    [[nodiscard]] std::int64_t cancel(OrderId id, OwnerId owner) noexcept;
    // 每次至多成交一对，回调期间只可查询，交付和结算成功后返回 true。
    [[nodiscard]] MatchResult match(const std::function<bool(const Trade&)>& settle);

    [[nodiscard]] MarketSnapshot capture() const { return state_; }
    [[nodiscard]] bool restore(MarketSnapshot snapshot);

private:
    MarketSnapshot state_;
    bool settling_ = false;
};

} // namespace gamekit::market
