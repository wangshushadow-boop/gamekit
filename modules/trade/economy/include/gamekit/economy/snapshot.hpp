#pragma once

#include "transaction.hpp"
#include "wallet.hpp"
#include <string>
#include <unordered_map>
#include <vector>

namespace gamekit::economy {
struct EconomyState {
    std::unordered_map<WalletId, Wallet> wallets;
    std::vector<Record> ledger;
    WalletId next_wallet = 1;
    // 仅保存冻结类请求的非空上下文，用于恢复后核对跨模块重试。
    std::unordered_map<RequestId, std::string> request_contexts;
};
}
