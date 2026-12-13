#pragma once

#include "gamekit/economy/economy_manager.hpp"
#include "gamekit/inventory/inventory_manager.hpp"
#include <cstdint>
#include <string>

namespace gamekit::composition {
// 宿主保存条款。首次请求号同时标识冻结和锁货，后续各批使用独立请求号。
struct EscrowTerms {
    economy::RequestId escrow_id;
    economy::TradeParty buyer;
    economy::TradeParty seller;
    std::string item_definition_id;
    std::uint32_t quantity;
    economy::Amount unit_price_minor;
};

namespace detail {
inline std::string escrow_context(const EscrowTerms& terms) {
    // 物品标识不含冒号。完整条款只写入首次冻结，后续流水通过冻结编号引用。
    const auto& [id, buyer, seller, item, quantity, price] = terms;
    return "escrow:" + std::to_string(buyer.wallet) + ":" + std::to_string(buyer.delivery_ref) +
           ":" + std::to_string(seller.wallet) + ":" + std::to_string(seller.delivery_ref) +
           ":" + item + ":" + std::to_string(quantity) + ":" + std::to_string(price);
}

inline economy::Error check_terms(const economy::EconomyManager& market, const EscrowTerms& terms) {
    const auto context = market.freeze_context(terms.escrow_id);
    if (!context) return context.error;
    return context.value == escrow_context(terms) ? ECONOMY_OK : ECONOMY_REQUEST_CONFLICT;
}

// 在新请求的回调中校验两份状态，重试已提交的请求时不能按当前余量重新裁决。
inline bool matches_reservation(const economy::EconomyManager& market, const inventory::InventoryManager& bags,
                                const EscrowTerms& terms) {
    const auto funds = market.remaining(terms.escrow_id);
    const auto stock = bags.reservation(terms.escrow_id);
    if (!funds || !stock || stock.value.source != terms.seller.delivery_ref ||
        stock.value.definition_id != terms.item_definition_id || stock.value.quantity != terms.quantity)
        return false;
    const auto amount = economy::calculate_price(terms.unit_price_minor, economy::base_bps, stock.value.remaining);
    return amount && funds.value == amount.value.total_price_minor;
}
}

[[nodiscard]] inline economy::Error open_escrow(economy::EconomyManager& market, inventory::InventoryManager& bags,
                                              const EscrowTerms& terms) {
    const auto& [id, buyer, seller, item, quantity, price] = terms;
    if (!id || !buyer.wallet || !seller.wallet || buyer.wallet == seller.wallet || !buyer.delivery_ref ||
        !seller.delivery_ref || buyer.delivery_ref == seller.delivery_ref || !price ||
        !economy::valid_identifier(item)) return ECONOMY_INVALID_ARGUMENT;
    const auto total = economy::calculate_price(price, economy::base_bps, quantity);
    if (!total) return total.error;
    return market.freeze(id, buyer.wallet, total.value.total_price_minor, [&](const auto&) {
        return market.same_currency(buyer.wallet, seller.wallet) &&
               bags.config(buyer.delivery_ref) && !bags.is_reserved(buyer.delivery_ref) &&
               bags.reserve(id, seller.delivery_ref, item, quantity) == inventory::InventoryError::none;
    }, detail::escrow_context(terms));
}

[[nodiscard]] inline economy::Error settle_escrow(economy::EconomyManager& market, inventory::InventoryManager& bags,
                                                const EscrowTerms& terms, economy::RequestId request_id,
                                                std::uint32_t quantity, std::uint32_t expected_remaining) {
    if (const auto e = detail::check_terms(market, terms)) return e;
    const auto amount = economy::calculate_price(terms.unit_price_minor, economy::base_bps, quantity);
    if (!amount) return amount.error;
    const auto context = "deliver:" + std::to_string(quantity) + ":" + std::to_string(expected_remaining);
    return market.transfer_frozen(request_id, terms.escrow_id, terms.buyer.wallet, terms.seller.wallet,
                                  amount.value.total_price_minor, [&](const auto&) {
        return detail::matches_reservation(market, bags, terms) &&
               bags.deliver(terms.escrow_id, terms.buyer.delivery_ref, quantity, expected_remaining)
                   == inventory::InventoryError::none;
    }, context);
}

[[nodiscard]] inline economy::Error release_escrow(economy::EconomyManager& market, inventory::InventoryManager& bags,
                                                 const EscrowTerms& terms, economy::RequestId request_id) {
    if (const auto e = detail::check_terms(market, terms)) return e;
    return market.release(request_id, terms.escrow_id, terms.buyer.wallet, [&](const auto&) {
        return detail::matches_reservation(market, bags, terms) &&
               bags.release(terms.escrow_id) == inventory::InventoryError::none;
    }, "escrow:release");
}
}
