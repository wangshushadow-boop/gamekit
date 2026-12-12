#include "gamekit/economy/economy_manager.hpp"
#include <utility>

namespace gamekit::economy {
Error EconomyManager::register_currency(CurrencyId id) {
    if (ledger_.delivering_ || !valid_identifier(id)) return ECONOMY_INVALID_ARGUMENT;
    return currencies_.insert(std::move(id)).second ? ECONOMY_OK : ECONOMY_DUPLICATE;
}

Error EconomyManager::register_market(MarketDefinition market) {
    if (ledger_.delivering_ || !valid_market(market)) return ECONOMY_INVALID_ARGUMENT;
    if (!currencies_.contains(market.currency_id)) return ECONOMY_UNKNOWN_CURRENCY;
    return markets_.try_emplace(market.id, std::move(market)).second ? ECONOMY_OK : ECONOMY_DUPLICATE;
}

Error EconomyManager::replace_market(MarketDefinition market, bool validate_only) {
    if (ledger_.delivering_ || !valid_market(market)) return ECONOMY_INVALID_ARGUMENT;
    auto it = markets_.find(market.id);
    if (it == markets_.end()) return ECONOMY_UNKNOWN_MARKET;
    if (it->second.currency_id != market.currency_id) return ECONOMY_UNKNOWN_CURRENCY;
    if (!validate_only) it->second = std::move(market);
    return ECONOMY_OK;
}

Result<Price> EconomyManager::quote(std::string_view market, std::string_view item,
                                    std::uint32_t operation, std::uint32_t quantity) const {
    const auto it = markets_.find(std::string(market));
    if (it == markets_.end()) return {ECONOMY_UNKNOWN_MARKET};
    return it->second.quote(item, operation, quantity);
}

Result<WalletId> EconomyManager::create_wallet(std::string_view currency) {
    if (ledger_.delivering_) return {ECONOMY_INVALID_ARGUMENT};
    const auto it = currencies_.find(CurrencyId(currency));
    if (it == currencies_.end()) return {ECONOMY_UNKNOWN_CURRENCY};
    if (!next_wallet_) return {ECONOMY_OVERFLOW};
    const auto id = next_wallet_;
    wallets_.emplace(id, Wallet{*it});
    ++next_wallet_;
    return {ECONOMY_OK, id};
}

Error EconomyManager::destroy_wallet(WalletId id) {
    if (ledger_.delivering_) return ECONOMY_INVALID_ARGUMENT;
    const auto it = wallets_.find(id);
    if (it == wallets_.end()) return ECONOMY_INVALID_WALLET;
    if (it->second.balance_minor) return ECONOMY_NOT_EMPTY;
    wallets_.erase(it);
    return ECONOMY_OK;
}

Result<Amount> EconomyManager::balance(WalletId id) const noexcept {
    const auto it = wallets_.find(id);
    if (it == wallets_.end()) return {ECONOMY_INVALID_WALLET};
    return {ECONOMY_OK, it->second.balance_minor};
}
}
