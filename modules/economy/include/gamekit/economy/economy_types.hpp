#pragma once
#include "economy_api.h"
#include <string>
#include <string_view>
#include <vector>
namespace gamekit::economy {
using Error=economy_error;using Price=economy_price;using Record=economy_record;
struct Quote {std::string item_definition_id;uint64_t buy_price_minor=0,sell_price_minor=0;};
struct MarketDefinition {uint32_t schema_version=1;std::string id,currency_id;std::vector<Quote> quotes;};
template<class T> struct Result{Error error=ECONOMY_OK;T value{};explicit operator bool()const noexcept{return error==ECONOMY_OK;}};
bool valid_identifier(std::string_view id) noexcept;
bool valid_market(const MarketDefinition&);
Error calculate_price(uint64_t base,uint32_t multiplier_bps,uint32_t quantity,Price& out) noexcept;
}
