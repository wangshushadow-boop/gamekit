#pragma once
#include "nautilus/systems/inventory_system.hpp"
namespace nautilus {
// 商店价格、钱包与流水归经济系统；距离许可由 Game 判断，物品交割由库存事务完成。
class EconomySystem {
public:
    void initialize(const std::filesystem::path& root,const Config& config);
    void apply_prices(const std::filesystem::path& root,bool validate_only);
    uint64_t player_gold() const;
    nautilus_shop_state shop(const InventorySystem& inventory,bool near_shop) const;
    uint32_t trade(InventorySystem& inventory,uint32_t action);
    bool restore_balances(const Config& config,const PlayerData& player,const PlanetProgress& world);
private:
    gamekit::economy::EconomyManager economy_;
    uint64_t player_wallet_=0,merchant_wallet_=0,next_request_=1;
};
}
