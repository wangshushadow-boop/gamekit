#pragma once

#include "currency.hpp"
#include "types.hpp"

namespace gamekit::economy {
using Price = economy_price;
inline constexpr std::uint32_t base_bps = 10000;

[[nodiscard]] Result<Price> calculate_price(Amount base, std::uint32_t multiplier_bps,
                                            std::uint32_t quantity) noexcept;
}
