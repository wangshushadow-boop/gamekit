#include "gamekit/economy/market.hpp"
#include <algorithm>
#include <unordered_set>

namespace gamekit::economy {
bool valid_identifier(std::string_view id) noexcept {
    return !id.empty() && id.size() <= 63 && std::ranges::all_of(id, [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
               (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.';
    });
}

bool valid_market(const MarketDefinition& market) {
    if (market.schema_version != 1 || !valid_identifier(market.id) ||
        !valid_identifier(market.currency_id) || market.quotes.empty()) return false;
    std::unordered_set<std::string_view> items;
    for (const auto& q : market.quotes) {
        if (!valid_identifier(q.item_definition_id) || !items.insert(q.item_definition_id).second ||
            !q.sell_price_minor || q.sell_price_minor > q.buy_price_minor) return false;
    }
    return true;
}

Result<Price> MarketDefinition::quote(std::string_view item, std::uint32_t operation,
                                       std::uint32_t quantity) const noexcept {
    if (operation != ECONOMY_BUY && operation != ECONOMY_SELL) return {ECONOMY_INVALID_ARGUMENT};
    const auto it = std::ranges::find(quotes, item, &Quote::item_definition_id);
    if (it == quotes.end()) return {ECONOMY_UNKNOWN_PRODUCT};
    const auto base = operation == ECONOMY_BUY ? it->buy_price_minor : it->sell_price_minor;
    return calculate_price(base, base_bps, quantity);
}
}
