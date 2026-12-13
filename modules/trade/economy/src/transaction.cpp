#include "gamekit/economy/economy_manager.hpp"
#include "posting.hpp"
#include <algorithm>
#include <limits>

namespace gamekit::economy {
namespace {
void copy_id(char (&out)[64], std::string_view id) noexcept {
    std::copy(id.begin(), id.end(), out);
    out[id.size()] = '\0';
}

bool same_request(const Record& old, const Record& next) noexcept {
    // 交易金额和币种是首次结算的结果。重试只核对调用方提交的参数。
    if (old.operation != next.operation || old.from_wallet != next.from_wallet ||
        old.to_wallet != next.to_wallet || old.source_ref != next.source_ref) return false;
    if (next.operation == ECONOMY_RELEASE) return true;
    if (next.operation != ECONOMY_BUY && next.operation != ECONOMY_SELL)
        return old.amount_minor == next.amount_minor;
    return old.quantity == next.quantity &&
           old.target_ref == next.target_ref && std::ranges::equal(old.market_id, next.market_id) &&
           std::ranges::equal(old.item_definition_id, next.item_definition_id);
}
}

Result<detail::Posting> detail::prepare(std::unordered_map<WalletId, Wallet>& wallets,
                                        const Record& record, Amount* remaining) noexcept {
    if (record.operation == ECONOMY_TRANSFER_FROZEN || record.operation == ECONOMY_RELEASE) {
        if (!remaining) return {ECONOMY_INVALID_FREEZE};
        if (!*remaining || *remaining < record.amount_minor) return {ECONOMY_INSUFFICIENT_FUNDS};
        if (record.operation == ECONOMY_RELEASE && *remaining != record.amount_minor)
            return {ECONOMY_INVALID_ARGUMENT};
    }
    if (!record.request_id || !record.amount_minor || record.from_wallet == record.to_wallet)
        return {ECONOMY_INVALID_ARGUMENT};
    const auto lookup = [&](WalletId id) -> Wallet* {
        const auto it = wallets.find(id);
        return it == wallets.end() ? nullptr : &it->second;
    };
    auto* from = lookup(record.from_wallet);
    auto* to = lookup(record.to_wallet);
    const auto amount = record.amount_minor;
    if ((record.from_wallet && !from) || (record.to_wallet && !to)) return {ECONOMY_INVALID_WALLET};
    const auto& currency = from ? from->currency_id : to->currency_id;
    if ((to && currency != to->currency_id) || (record.currency_id[0] && currency != record.currency_id))
        return {ECONOMY_UNKNOWN_CURRENCY};
    // 划拨和解冻只能动用指定冻结单，其余扣款（含新冻结）只看可用额。
    if (from && !remaining && from->available() < amount) return {ECONOMY_INSUFFICIENT_FUNDS};
    if (to && amount > std::numeric_limits<Amount>::max() - to->balance_minor) return {ECONOMY_OVERFLOW};
    return {ECONOMY_OK, {from, to, amount, remaining, record.operation}};
}

Error EconomyManager::execute(Record record, const Delivery& deliver, std::string_view context) {
    if (ledger_.delivering_ || !record.request_id) return ECONOMY_INVALID_ARGUMENT;
    if (const auto* old = ledger_.find(record.request_id))
        return same_request(ledger_.records_[old->index], record) && old->context == context
            ? ECONOMY_OK : ECONOMY_REQUEST_CONFLICT;

    if (record.operation == ECONOMY_BUY || record.operation == ECONOMY_SELL) {
        const auto it = markets_.find(record.market_id);
        if (it == markets_.end()) return ECONOMY_UNKNOWN_MARKET;
        const auto price = it->second.quote(record.item_definition_id, record.operation, record.quantity);
        if (!price) return price.error;
        record.amount_minor = price.value.total_price_minor;
        copy_id(record.currency_id, it->second.currency_id);
    }
    if (!context.empty()) record.target_ref = context.size();
    auto* remaining = ledger_.frozen_source(record);
    if (record.operation == ECONOMY_RELEASE && remaining) record.amount_minor = *remaining;
    const auto posting = detail::prepare(wallets_, record, remaining);
    if (!posting) return posting.error;
    if (!record.currency_id[0]) {
        const auto& p = posting.value;
        copy_id(record.currency_id, (p.from ? p.from : p.to)->currency_id);
    }
    if (const auto e = ledger_.append(record, deliver, context); e != ECONOMY_OK) return e;
    posting.value.apply();
    return ECONOMY_OK;
}

Error EconomyManager::deposit(RequestId request, WalletId wallet, Amount amount) {
    if (!wallet) return ECONOMY_INVALID_WALLET;
    Record r{};
    r.request_id = request;
    r.operation = ECONOMY_DEPOSIT;
    r.to_wallet = wallet;
    r.amount_minor = amount;
    return execute(r);
}

Error EconomyManager::withdraw(RequestId request, WalletId wallet, Amount amount) {
    if (!wallet) return ECONOMY_INVALID_WALLET;
    Record r{};
    r.request_id = request;
    r.operation = ECONOMY_WITHDRAW;
    r.from_wallet = wallet;
    r.amount_minor = amount;
    return execute(r);
}

Error EconomyManager::transfer(RequestId request, WalletId from, WalletId to, Amount amount) {
    if (!from || !to) return ECONOMY_INVALID_WALLET;
    Record r{};
    r.request_id = request;
    r.operation = ECONOMY_TRANSFER;
    r.from_wallet = from;
    r.to_wallet = to;
    r.amount_minor = amount;
    return execute(r);
}

Error EconomyManager::freeze(RequestId request, WalletId wallet, Amount amount,
                             const Delivery& deliver, std::string_view context) {
    if (!wallet) return ECONOMY_INVALID_WALLET;
    Record r{};
    r.request_id = request;
    r.operation = ECONOMY_FREEZE;
    r.from_wallet = wallet;
    r.source_ref = request;
    r.amount_minor = amount;
    return execute(r, deliver, context);
}

Error EconomyManager::transfer_frozen(RequestId request, RequestId freeze_id, WalletId from, WalletId to,
                                      Amount amount, const Delivery& deliver, std::string_view context) {
    if (!from || !to) return ECONOMY_INVALID_WALLET;
    Record r{};
    r.request_id = request;
    r.operation = ECONOMY_TRANSFER_FROZEN;
    r.from_wallet = from;
    r.to_wallet = to;
    r.source_ref = freeze_id;
    r.amount_minor = amount;
    return execute(r, deliver, context);
}

Error EconomyManager::release(RequestId request, RequestId freeze_id, WalletId wallet,
                              const Delivery& deliver, std::string_view context) {
    if (!wallet) return ECONOMY_INVALID_WALLET;
    Record r{};
    r.request_id = request;
    r.operation = ECONOMY_RELEASE;
    r.from_wallet = wallet;
    r.source_ref = freeze_id;
    return execute(r, deliver, context);
}

Error EconomyManager::settle(const TradeRequest& request, const Delivery& deliver) {
    const auto& [id, market, item, operation, quantity, player, merchant] = request;
    if (!deliver || !quantity || (operation != ECONOMY_BUY && operation != ECONOMY_SELL) ||
        !player.wallet || !merchant.wallet || player.wallet == merchant.wallet ||
        !player.delivery_ref || !merchant.delivery_ref || player.delivery_ref == merchant.delivery_ref ||
        !valid_identifier(market) || !valid_identifier(item)) return ECONOMY_INVALID_ARGUMENT;
    const auto& buyer = operation == ECONOMY_BUY ? player : merchant;
    const auto& seller = operation == ECONOMY_BUY ? merchant : player;
    Record r{};
    r.request_id = id;
    r.operation = operation;
    r.quantity = quantity;
    r.from_wallet = buyer.wallet;
    r.to_wallet = seller.wallet;
    r.source_ref = seller.delivery_ref;
    r.target_ref = buyer.delivery_ref;
    copy_id(r.market_id, market);
    copy_id(r.item_definition_id, item);
    return execute(r, deliver);
}
}
