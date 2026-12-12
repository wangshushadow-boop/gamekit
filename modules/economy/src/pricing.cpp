#include "gamekit/economy/pricing.hpp"
#include <limits>

namespace gamekit::economy {
Result<Price> calculate_price(Amount base, std::uint32_t bps, std::uint32_t quantity) noexcept {
    if (!quantity || bps > 1000000) return {ECONOMY_INVALID_ARGUMENT};
    constexpr auto limit = std::numeric_limits<Amount>::max();

    // 先分解商和余数，避免中间乘积溢出。按基点对单价向下取整后再乘数量。
    const auto whole = base / base_bps;
    if (bps && whole > limit / bps) return {ECONOMY_OVERFLOW};
    const auto high = whole * bps;
    const auto low = (base % base_bps) * bps / base_bps;
    if (low > limit - high) return {ECONOMY_OVERFLOW};
    const auto unit = high + low;
    if (unit > limit / quantity) return {ECONOMY_OVERFLOW};
    return {ECONOMY_OK, {unit, unit * quantity}};
}
}
