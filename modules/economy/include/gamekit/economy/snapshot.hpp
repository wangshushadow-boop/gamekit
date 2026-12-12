#pragma once

#include "transaction.hpp"
#include "wallet.hpp"
#include <unordered_map>
#include <vector>

namespace gamekit::economy {
struct EconomyState {
    std::unordered_map<WalletId, Wallet> wallets;
    std::vector<Record> ledger;
    WalletId next_wallet = 1;
};
}
