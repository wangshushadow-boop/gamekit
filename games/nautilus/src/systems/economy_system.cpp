#include "nautilus/systems/economy_system.hpp"
#include "nautilus/nautilus_config.hpp"
#include "gamekit/economy/template_loader.hpp"
#include <stdexcept>
#include <utility>
namespace nautilus {
namespace ec=gamekit::economy;
namespace {
void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
template<class T> auto value(T result){require(bool(result),"Game Kit operation failed");return std::move(result.value);}
}
void EconomySystem::load_catalog(const std::filesystem::path& root){
    if(storage_->loaded)return;
    auto market=value(ec::load_template(root/"templates/economy/shop.yaml"));
    require(economy_.register_currency(market.currency_id)==ECONOMY_OK,"currency");
    currency_=market.currency_id;
    require(economy_.register_market(std::move(market))==ECONOMY_OK,"market");
    storage_->loaded=true;
}
void EconomySystem::initialize(const std::filesystem::path& root,const Config& config){
    load_catalog(root);
    merchant_wallet_=create_wallet(config.merchant_gold);
}
EconomySystem::~EconomySystem(){
    if(merchant_wallet_)try{restore_member_gold(merchant_wallet_,0);economy_.destroy_wallet(merchant_wallet_);}catch(...){}
}
uint64_t EconomySystem::create_wallet(uint64_t gold){
    auto wallet=value(economy_.create_wallet(currency_));
    if(gold&&economy_.deposit(next_request_++,wallet,gold)!=ECONOMY_OK){economy_.destroy_wallet(wallet);throw std::runtime_error("initialize wallet balance");}
    return wallet;
}
uint64_t EconomySystem::balance(uint64_t wallet)const{return value(economy_.balance(wallet));}
void EconomySystem::restore_member_gold(uint64_t wallet,uint64_t gold){
    const auto old=balance(wallet);
    if(old<gold)require(economy_.deposit(next_request_++,wallet,gold-old)==ECONOMY_OK,"restore gold");
    if(old>gold)require(economy_.withdraw(next_request_++,wallet,old-gold)==ECONOMY_OK,"restore gold");
}
void EconomySystem::release_wallet(uint64_t wallet){
    // 已提交的离线数据接管资产；场景释放运行时钱包，不执行跨玩家转账。
    require(wallet&&wallet!=merchant_wallet_,"release actor wallet");
    restore_member_gold(wallet,0);
    require(economy_.destroy_wallet(wallet)==ECONOMY_OK,"destroy actor wallet");
}
void EconomySystem::apply_prices(const std::filesystem::path& root,bool validate_only){
    auto market=value(ec::load_template(root/"templates/economy/shop.yaml"));
    auto candidate=economy_;
    require(candidate.replace_market(std::move(market))==ECONOMY_OK,"市场名称或货币与现有钱包不符");
    for(auto item:{"nautilus_berry","nautilus_seed","nautilus_steel_tool"})
        require(bool(candidate.quote("nautilus_shop",item,ECONOMY_BUY,1)),"商店缺少必需的商品报价");
    if(!validate_only)economy_=std::move(candidate);
}
nautilus_shop_state EconomySystem::shop(const InventorySystem& inventory,ActorId actor,uint64_t wallet,bool near_shop) const {
    return {balance(wallet),value(economy_.balance(merchant_wallet_)),
        value(economy_.quote("nautilus_shop","nautilus_berry",ECONOMY_BUY,1)).unit_price_minor,
        value(economy_.quote("nautilus_shop","nautilus_berry",ECONOMY_SELL,1)).unit_price_minor,
        value(economy_.quote("nautilus_shop","nautilus_seed",ECONOMY_BUY,1)).unit_price_minor,
        value(economy_.quote("nautilus_shop","nautilus_steel_tool",ECONOMY_BUY,1)).unit_price_minor,
        inventory.owned_count(actor,"nautilus_seed"),inventory.merchant_item_count("nautilus_berry"),inventory.merchant_item_count("nautilus_seed"),
        inventory.owns_definition(actor,"nautilus_steel_tool")?1u:0u,inventory.worn_for(actor,0)==static_cast<uint32_t>(inventory.gear_index("nautilus_steel_tool")+1)?1u:0u,inventory.merchant_item_count("nautilus_steel_tool"),
        near_shop?1u:0u,0};
}

}
