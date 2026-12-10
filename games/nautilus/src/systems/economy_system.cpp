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
void EconomySystem::initialize(const std::filesystem::path& root,const Config& config){
    auto market=value(ec::load_template(root/"templates/economy/shop.yaml"));
    require(economy_.register_currency(market.currency_id)==ECONOMY_OK,"currency");
    currency_=market.currency_id;
    player_wallet_=value(economy_.create_wallet(market.currency_id));
    merchant_wallet_=value(economy_.create_wallet(market.currency_id));
    require(economy_.register_market(std::move(market))==ECONOMY_OK,"market");
    if(config.player_gold)require(economy_.deposit(next_request_++,player_wallet_,config.player_gold)==ECONOMY_OK,"player gold");
    if(config.merchant_gold)require(economy_.deposit(next_request_++,merchant_wallet_,config.merchant_gold)==ECONOMY_OK,"merchant gold");
}
uint64_t EconomySystem::create_guest_wallet(uint64_t gold){
    auto wallet=value(economy_.create_wallet(currency_));
    if(gold)require(economy_.deposit(next_request_++,wallet,gold)==ECONOMY_OK,"guest gold");
    return wallet;
}
uint64_t EconomySystem::balance(uint64_t wallet)const{return value(economy_.balance(wallet));}
void EconomySystem::restore_member_gold(uint64_t wallet,uint64_t gold){
    if(!wallet)wallet=player_wallet_;
    const auto old=balance(wallet);
    if(old<gold)require(economy_.deposit(next_request_++,wallet,gold-old)==ECONOMY_OK,"restore gold");
    if(old>gold)require(economy_.withdraw(next_request_++,wallet,old-gold)==ECONOMY_OK,"restore gold");
}
void EconomySystem::apply_prices(const std::filesystem::path& root,bool validate_only){
    auto market=value(ec::load_template(root/"templates/economy/shop.yaml"));
    auto candidate=economy_;
    require(candidate.replace_market(std::move(market))==ECONOMY_OK,"市场名称或货币与现有钱包不符");
    for(auto item:{"nautilus_berry","nautilus_seed","nautilus_steel_tool"})
        require(bool(candidate.quote("nautilus_shop",item,ECONOMY_BUY,1)),"商店缺少必需的商品报价");
    if(!validate_only)economy_=std::move(candidate);
}
uint64_t EconomySystem::player_gold() const{return value(economy_.balance(player_wallet_));}
nautilus_shop_state EconomySystem::shop(const InventorySystem& inventory,bool near_shop) const {
    return {value(economy_.balance(player_wallet_)),value(economy_.balance(merchant_wallet_)),
        value(economy_.quote("nautilus_shop","nautilus_berry",ECONOMY_BUY,1)).unit_price_minor,
        value(economy_.quote("nautilus_shop","nautilus_berry",ECONOMY_SELL,1)).unit_price_minor,
        value(economy_.quote("nautilus_shop","nautilus_seed",ECONOMY_BUY,1)).unit_price_minor,
        value(economy_.quote("nautilus_shop","nautilus_steel_tool",ECONOMY_BUY,1)).unit_price_minor,
        inventory.player_item_count("nautilus_seed"),inventory.merchant_item_count("nautilus_berry"),inventory.merchant_item_count("nautilus_seed"),
        inventory.owns_definition("nautilus_steel_tool")?1u:0u,inventory.worn(0)==static_cast<uint32_t>(inventory.gear_index("nautilus_steel_tool")+1)?1u:0u,inventory.merchant_item_count("nautilus_steel_tool"),
        near_shop?1u:0u,0};
}

uint32_t EconomySystem::trade(InventorySystem& inventory,uint32_t action){
    return inventory.trade(economy_,next_request_,player_wallet_,merchant_wallet_,action);
}
bool EconomySystem::restore_balances(const Config& config,const PlayerData& player,const PlanetProgress& world){
    auto set_balance=[&](uint64_t wallet,uint64_t initial,uint64_t desired){
        if(desired>initial)return economy_.deposit(next_request_++,wallet,desired-initial)==ECONOMY_OK;
        if(desired<initial)return economy_.withdraw(next_request_++,wallet,initial-desired)==ECONOMY_OK;
        return true;
    };
    return set_balance(player_wallet_,config.player_gold,player.gold)&&set_balance(merchant_wallet_,config.merchant_gold,world.merchant_gold);
}
}
