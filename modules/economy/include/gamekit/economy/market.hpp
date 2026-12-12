#pragma once

#include "pricing.hpp"
#include <vector>

namespace gamekit::economy {
struct Quote {
    std::string item_definition_id;
    Amount buy_price_minor = 0;
    Amount sell_price_minor = 0;
};

struct MarketDefinition {
    std::uint32_t schema_version = 1;
    std::string id;
    CurrencyId currency_id;
    std::vector<Quote> quotes;

    [[nodiscard]] Result<Price> quote(std::string_view item, std::uint32_t operation,
                                      std::uint32_t quantity) const noexcept;
};

bool valid_market(const MarketDefinition& market);
}
