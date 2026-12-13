#include "gamekit/economy/economy_manager.hpp"
#include "posting.hpp"
#include <algorithm>

namespace gamekit::economy {
namespace {
bool canonical(const char (&id)[64]) noexcept {
    const auto end = std::find(id, id + 64, '\0');
    return end != id + 64 && std::all_of(end, id + 64, [](char c) { return c == 0; });
}

bool valid_record(const Record& r, std::size_t context_size) noexcept {
    if (!canonical(r.market_id) || !canonical(r.item_definition_id) || !canonical(r.currency_id) ||
        !valid_identifier(r.currency_id)) return false;
    if ((r.operation == ECONOMY_DEPOSIT) != (r.from_wallet == 0)) return false;
    const bool no_payee = r.operation == ECONOMY_WITHDRAW || r.operation == ECONOMY_FREEZE ||
                          r.operation == ECONOMY_RELEASE;
    if (no_payee != (r.to_wallet == 0)) return false;
    if (r.operation == ECONOMY_FREEZE || r.operation == ECONOMY_TRANSFER_FROZEN || r.operation == ECONOMY_RELEASE)
        return r.source_ref && (r.operation != ECONOMY_FREEZE || r.source_ref == r.request_id) &&
               !r.quantity && !r.market_id[0] && !r.item_definition_id[0] && r.target_ref == context_size;
    if (context_size) return false;
    if (r.operation == ECONOMY_BUY || r.operation == ECONOMY_SELL)
        return r.quantity && r.amount_minor % r.quantity == 0 && r.source_ref && r.target_ref &&
               r.source_ref != r.target_ref && valid_identifier(r.market_id) && valid_identifier(r.item_definition_id);
    return r.operation >= ECONOMY_DEPOSIT && r.operation <= ECONOMY_TRANSFER &&
           !r.quantity && !r.source_ref && !r.target_ref && !r.market_id[0] && !r.item_definition_id[0];
}
}

EconomyState EconomyManager::capture() const {
    EconomyState state{wallets_, ledger_.records_, next_wallet_, {}};
    for (const auto& [id, entry] : ledger_.requests_) {
        if (entry.index < ledger_.size() && !entry.context.empty())
            state.request_contexts.emplace(id, entry.context);
    }
    return state;
}

bool EconomyManager::restore(EconomyState state, Error* error) {
    const auto finish = [error](Error code) {
        if (error) *error = code;
        return code == ECONOMY_OK;
    };
    if (ledger_.delivering_ || !wallets_.empty() || ledger_.size() || next_wallet_ != 1)
        return finish(ECONOMY_INVALID_ARGUMENT);
    const auto valid_id = [&](WalletId id) { return id && (!state.next_wallet || id < state.next_wallet); };

    // 校验时只重放资金变动。历史价格取自流水，不重新报价、不执行交付。
    std::unordered_map<WalletId, Wallet> replay;
    Ledger history;
    history.records_ = std::move(state.ledger);
    history.requests_.reserve(history.records_.size());
    for (const auto& [id, wallet] : state.wallets) {
        if (!valid_id(id) || !currencies_.contains(wallet.currency_id)) return finish(ECONOMY_INVALID_ARGUMENT);
        replay.emplace(id, Wallet{wallet.currency_id});
    }
    for (std::size_t i = 0; i < history.records_.size(); ++i) {
        const auto& r = history.records_[i];
        auto context = state.request_contexts.extract(r.request_id);
        if (context && context.mapped().empty()) return finish(ECONOMY_INVALID_ARGUMENT);
        if (!valid_record(r, context ? context.mapped().size() : 0) || !currencies_.contains(r.currency_id))
            return finish(ECONOMY_INVALID_ARGUMENT);
        if (r.market_id[0]) {
            const auto market = markets_.find(r.market_id);
            if (market == markets_.end() || market->second.currency_id != r.currency_id)
                return finish(ECONOMY_INVALID_ARGUMENT);
        }
        for (auto id : {r.from_wallet, r.to_wallet}) {
            if (!id) continue;
            if (!valid_id(id)) return finish(ECONOMY_INVALID_ARGUMENT);
            replay.try_emplace(id, Wallet{r.currency_id});
        }
        // 只有已重放的冻结请求才能被引用，余款从流水推导，不信任额外缓存。
        const auto posting = detail::prepare(replay, r, history.frozen_source(r));
        if (!posting) return finish(ECONOMY_INVALID_ARGUMENT);
        Ledger::Entry entry{i, r.operation == ECONOMY_FREEZE ? r.amount_minor : 0,
                            context ? std::move(context.mapped()) : std::string{}};
        if (!history.requests_.emplace(r.request_id, std::move(entry)).second)
            return finish(ECONOMY_INVALID_ARGUMENT);
        posting.value.apply();
    }
    if (!state.request_contexts.empty()) return finish(ECONOMY_INVALID_ARGUMENT);
    // 已注销钱包也参与历史重放，期末余额必须为零。
    for (const auto& [id, wallet] : replay) {
        const auto it = state.wallets.find(id);
        if (wallet.balance_minor != (it == state.wallets.end() ? 0 : it->second.balance_minor) ||
            wallet.frozen_minor != (it == state.wallets.end() ? 0 : it->second.frozen_minor))
            return finish(ECONOMY_INVALID_ARGUMENT);
    }
    wallets_.swap(state.wallets);
    ledger_ = std::move(history);
    next_wallet_ = state.next_wallet;
    return finish(ECONOMY_OK);
}
}
