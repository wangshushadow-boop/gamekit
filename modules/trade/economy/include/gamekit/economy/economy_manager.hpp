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
    // 调价仅更新已登记市场的报价，保留币种和历史成交记录。
    [[nodiscard]] Result<MarketDefinition> config(std::string_view id) const;
    [[nodiscard]] Error validate_config(const MarketDefinition& market) const;
    [[nodiscard]] Error apply_config(MarketDefinition market);
    Result<Price> quote(std::string_view market, std::string_view item, std::uint32_t operation,
                        std::uint32_t quantity) const;

    Result<WalletId> create_wallet(std::string_view currency);
    Error destroy_wallet(WalletId wallet);
    [[nodiscard]] bool same_currency(WalletId a, WalletId b) const noexcept;
    Result<Amount> balance(WalletId wallet) const noexcept;
    Result<Amount> available(WalletId wallet) const noexcept;
    Result<Amount> frozen(WalletId wallet) const noexcept;
    Result<Amount> remaining(RequestId freeze_id) const noexcept;
    Result<std::string> freeze_context(RequestId freeze_id) const;
    Error deposit(RequestId request, WalletId wallet, Amount amount);
    Error withdraw(RequestId request, WalletId wallet, Amount amount);
    Error transfer(RequestId request, WalletId from, WalletId to, Amount amount);
    Error settle(const TradeRequest& request, const Delivery& deliver);

    // 冻结请求编号即冻结编号。划拨按批扣款，解冻一次释放该笔余款。
    Error freeze(RequestId request, WalletId wallet, Amount amount,
                 const Delivery& deliver = {}, std::string_view request_context = {});
    Error transfer_frozen(RequestId request, RequestId freeze_id, WalletId from, WalletId to, Amount amount,
                          const Delivery& deliver = {}, std::string_view request_context = {});
    Error release(RequestId request, RequestId freeze_id, WalletId wallet,
                  const Delivery& deliver = {}, std::string_view request_context = {});

    const Ledger& ledger() const noexcept { return ledger_; }
    EconomyState capture() const;
    [[nodiscard]] bool restore(EconomyState state, Error* error = nullptr);

private:
    Error execute(Record record, const Delivery& deliver = {}, std::string_view request_context = {});
    std::unordered_set<CurrencyId> currencies_;
    std::unordered_map<std::string, MarketDefinition> markets_;
    std::unordered_map<WalletId, Wallet> wallets_;
    Ledger ledger_;
    WalletId next_wallet_ = 1;
};
}
