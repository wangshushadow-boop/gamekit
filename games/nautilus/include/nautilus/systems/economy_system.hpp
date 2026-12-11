#pragma once
#include "nautilus/systems/inventory_system.hpp"
namespace nautilus {
// 商店价格、钱包与流水归经济系统；距离许可由 Game 判断，物品交割由库存事务完成。
class EconomySystem {
public:
    class Storage {friend class EconomySystem;public: Storage()=default;private:
        std::string currency;gamekit::economy::EconomyManager economy;uint64_t next_request=1;bool loaded=false;
    };
    explicit EconomySystem(std::shared_ptr<Storage> storage={}):storage_(storage?std::move(storage):std::make_shared<Storage>()),currency_(storage_->currency),economy_(storage_->economy),next_request_(storage_->next_request){}
    ~EconomySystem();
    EconomySystem(const EconomySystem&)=delete;
    EconomySystem& operator=(const EconomySystem&)=delete;
    void load_catalog(const std::filesystem::path& root);
    std::shared_ptr<Storage> storage()const noexcept{return storage_;}
    void initialize(const std::filesystem::path& root,const Config& config);
    void apply_prices(const std::filesystem::path& root,bool validate_only);
    uint64_t create_wallet(uint64_t gold);
    void release_wallet(uint64_t wallet);
    uint64_t merchant_gold()const{return balance(merchant_wallet_);}
    uint64_t balance(uint64_t wallet)const;
    void restore_member_gold(uint64_t wallet,uint64_t gold);
    uint32_t trade_actor(InventorySystem& inventory,ActorId actor,uint64_t wallet,uint32_t action){
        return inventory.trade(economy_,next_request_,wallet,merchant_wallet_,action,actor);
    }
    nautilus_shop_state shop(const InventorySystem& inventory,ActorId actor,uint64_t wallet,bool near_shop) const;
    void restore_merchant_gold(uint64_t gold){restore_member_gold(merchant_wallet_,gold);}
private:
    std::shared_ptr<Storage> storage_;
    std::string& currency_;
    gamekit::economy::EconomyManager& economy_;
    uint64_t merchant_wallet_=0;
    uint64_t& next_request_;
};
}
