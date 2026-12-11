#pragma once
#include "nautilus/systems/inventory_system.hpp"
namespace nautilus {
// 商店价格、钱包与流水归经济系统；距离许可由 Game 判断，物品交割由库存事务完成。
class EconomySystem {
public:
    void initialize(const std::filesystem::path& root,const Config& config);
    void apply_prices(const std::filesystem::path& root,bool validate_only);
    uint64_t create_wallet(uint64_t gold);
    void release_wallet(uint64_t wallet);
    uint64_t player_wallet()const noexcept{return player_wallet_;}
    uint64_t merchant_gold()const{return balance(merchant_wallet_);}
    uint64_t balance(uint64_t wallet)const;
    void restore_member_gold(uint64_t wallet,uint64_t gold);
    uint32_t trade_actor(InventorySystem& inventory,ActorId actor,uint64_t wallet,uint32_t action){
        return inventory.trade(economy_,next_request_,wallet,merchant_wallet_,action,actor);
    }
    uint64_t player_gold() const;
    nautilus_shop_state shop(const InventorySystem& inventory,bool near_shop) const;
    uint32_t trade(InventorySystem& inventory,uint32_t action);
    bool restore_balances(const Config& config,const PlayerData& player,const PlanetProgress& world);
private:
    std::string currency_;
    gamekit::economy::EconomyManager economy_;
    uint64_t player_wallet_=0,merchant_wallet_=0,next_request_=1;
};
}
