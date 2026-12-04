#pragma once
#include "economy_types.hpp"
#include "gamekit/inventory/inventory_manager.hpp"
#include <functional>
#include <span>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
namespace gamekit::economy {
class EconomyManager {
public:
    Error register_currency(std::string id);
    Error replace_market(MarketDefinition market);
    Error register_market(MarketDefinition market);
    Result<uint64_t> create_wallet(std::string_view currency);
    Error destroy_wallet(uint64_t wallet);
    Result<uint64_t> balance(uint64_t wallet)const;
    Error deposit(uint64_t request,uint64_t wallet,uint64_t amount);
    Error withdraw(uint64_t request,uint64_t wallet,uint64_t amount);
    Error transfer(uint64_t request,uint64_t from,uint64_t to,uint64_t amount);
    Result<Price> quote(std::string_view market,std::string_view item,uint32_t operation,uint32_t quantity)const;
    Error trade(inventory::InventoryManager& inventory,uint64_t request,std::string_view market,std::string_view item,
        uint32_t operation,uint32_t quantity,uint64_t player_wallet,uint64_t merchant_wallet,uint64_t player_inventory,uint64_t merchant_inventory);
    uint64_t ledger_count()const noexcept{return ledger_.size();}
    Error get_ledger(uint64_t offset,std::span<Record> out,uint32_t& written)const noexcept;
private:
    struct Wallet{std::string currency;uint64_t balance=0;};
    // 完成所有分配后才执行物品交割，成功后钱包与流水提交不再分配。
    Error execute(Record record,const std::function<bool()>& commit_inventory={});
    std::unordered_set<std::string> currencies_;
    std::unordered_map<std::string,MarketDefinition> markets_;
    std::unordered_map<uint64_t,Wallet> wallets_;
    std::vector<Record> ledger_;
    std::unordered_map<uint64_t,std::size_t> requests_;
    uint64_t next_wallet_=1;
    inventory::InventoryManager* inventory_=nullptr;
};
}
