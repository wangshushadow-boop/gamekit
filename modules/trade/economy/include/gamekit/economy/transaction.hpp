#pragma once

#include "types.hpp"
#include <functional>

namespace gamekit::economy {
using Record = economy_record;
using Delivery = std::function<bool(const Record&)>;

struct TradeParty {
    WalletId wallet;
    std::uint64_t delivery_ref;
};

// 商品与市场名称在同步调用期间借用，交付引用只由宿主解释。
struct TradeRequest {
    RequestId request_id;
    std::string_view market_id;
    std::string_view item_definition_id;
    std::uint32_t operation;
    std::uint32_t quantity;
    TradeParty player;
    TradeParty merchant;
};
}
