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

Result<MarketDefinition> EconomyManager::config(std::string_view id) const {
    const auto it = markets_.find(std::string(id));
    if (it == markets_.end()) return {ECONOMY_UNKNOWN_MARKET};
    return {ECONOMY_OK, it->second};
}

Error EconomyManager::validate_config(const MarketDefinition& market) const {
    if (ledger_.delivering_ || !valid_market(market)) return ECONOMY_INVALID_ARGUMENT;
    const auto it = markets_.find(market.id);
    if (it == markets_.end()) return ECONOMY_UNKNOWN_MARKET;
    if (it->second.currency_id != market.currency_id) return ECONOMY_UNKNOWN_CURRENCY;
    return ECONOMY_OK;
}

Error EconomyManager::apply_config(MarketDefinition market) {
    if (const auto error = validate_config(market)) return error;
    markets_.at(market.id).quotes = std::move(market.quotes);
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

bool EconomyManager::same_currency(WalletId a, WalletId b) const noexcept {
    const auto first = wallets_.find(a);
    const auto second = wallets_.find(b);
    return first != wallets_.end() && second != wallets_.end() &&
           first->second.currency_id == second->second.currency_id;
}

Result<Amount> EconomyManager::balance(WalletId id) const noexcept {
    const auto it = wallets_.find(id);
    if (it == wallets_.end()) return {ECONOMY_INVALID_WALLET};
    return {ECONOMY_OK, it->second.balance_minor};
}

Result<Amount> EconomyManager::available(WalletId id) const noexcept {
    const auto it = wallets_.find(id);
    if (it == wallets_.end()) return {ECONOMY_INVALID_WALLET};
    return {ECONOMY_OK, it->second.available()};
}

Result<Amount> EconomyManager::frozen(WalletId id) const noexcept {
    const auto it = wallets_.find(id);
    if (it == wallets_.end()) return {ECONOMY_INVALID_WALLET};
    return {ECONOMY_OK, it->second.frozen_minor};
}

Result<Amount> EconomyManager::remaining(RequestId freeze_id) const noexcept {
    const auto* entry = ledger_.find(freeze_id);
    if (!entry || ledger_.records_[entry->index].operation != ECONOMY_FREEZE)
        return {ECONOMY_INVALID_FREEZE};
    return {ECONOMY_OK, entry->remaining};
}

Result<std::string> EconomyManager::freeze_context(RequestId freeze_id) const {
    const auto* entry = ledger_.find(freeze_id);
    if (!entry || ledger_.records_[entry->index].operation != ECONOMY_FREEZE)
        return {ECONOMY_INVALID_FREEZE};
    return {ECONOMY_OK, entry->context};
}
}
