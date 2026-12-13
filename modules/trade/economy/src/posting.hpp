#pragma once

#include "gamekit/economy/snapshot.hpp"

namespace gamekit::economy::detail {
// 只在一次串行操作内借用钱包，校验后直到提交前不得修改钱包集合。
struct Posting {
    Wallet* from = nullptr;
    Wallet* to = nullptr;
    Amount amount = 0;
    Amount* remaining = nullptr;
    std::uint32_t operation = 0;

    void apply() const noexcept {
        if (operation == ECONOMY_FREEZE) {
            from->frozen_minor += amount;
            return;
        }
        if (remaining) {
            from->frozen_minor -= amount;
            *remaining -= amount;
            if (operation == ECONOMY_RELEASE) return;
        }
        if (from) from->balance_minor -= amount;
        if (to) to->balance_minor += amount;
    }
};

Result<Posting> prepare(std::unordered_map<WalletId, Wallet>& wallets, const Record& record,
                        Amount* remaining) noexcept;
}
