#pragma once

#include "ledger.hpp"
#include "market.hpp"
#include "snapshot.hpp"
#include <unordered_map>
#include <unordered_set>

namespace gamekit::economy {
// 每份账务由宿主串行驱动，交付回调不得重入写操作。
class EconomyManager {
public:
    EconomyManager() = default;
    EconomyManager(const EconomyManager&) = delete;
    EconomyManager& operator=(const EconomyManager&) = delete;

    Error register_currency(CurrencyId id);
    Error register_market(MarketDefinition market);
    Error replace_market(MarketDefinition market, bool validate_only = false);
    Result<Price> quote(std::string_view market, std::string_view item, std::uint32_t operation,
                        std::uint32_t quantity) const;

    Result<WalletId> create_wallet(std::string_view currency);
    Error destroy_wallet(WalletId wallet);
    Result<Amount> balance(WalletId wallet) const noexcept;
    Error deposit(RequestId request, WalletId wallet, Amount amount);
    Error withdraw(RequestId request, WalletId wallet, Amount amount);
    Error transfer(RequestId request, WalletId from, WalletId to, Amount amount);
    Error settle(const TradeRequest& request, const Delivery& deliver);

    const Ledger& ledger() const noexcept { return ledger_; }
    EconomyState capture() const;
    [[nodiscard]] bool restore(EconomyState state, Error* error = nullptr);

private:
    Error execute(Record record, const Delivery& deliver = {});
    std::unordered_set<CurrencyId> currencies_;
    std::unordered_map<std::string, MarketDefinition> markets_;
    std::unordered_map<WalletId, Wallet> wallets_;
    Ledger ledger_;
    WalletId next_wallet_ = 1;
};
}
