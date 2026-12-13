#include "nautilus/ecs/systems/economy_system.hpp"
#include "nautilus/rules/config_document.hpp"
#include "nautilus/rules/nautilus_config.hpp"
#include "gamekit/economy/template_loader.hpp"
#include <stdexcept>
#include <utility>
#include <string_view>
namespace nautilus {
namespace ec=gamekit::economy;
namespace {
void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
constexpr std::string_view shop_id="nautilus_shop";

ec::MarketDefinition load_shop(const std::filesystem::path& root,const InventorySystem& inventory){
    auto market=ec::parse_template(load_section(root,"trade.economy.shop"));
    require(market.id==shop_id,"商店市场标识无效");
    for(const auto& quote:market.quotes)
        if(!inventory.valid_item(quote.item_definition_id))throw std::runtime_error("商品物品不存在："+quote.item_definition_id);
    const auto& roles=inventory.roles();
    for(const auto* item:{&roles.berry,&roles.seed,&roles.steel_tool})
        require(bool(market.quote(*item,ECONOMY_BUY,1)),"商店缺少必需的商品报价");
    return market;
}

template<class T> auto value(T result){require(bool(result),"Game Kit operation failed");return std::move(result.value);}
}
void EconomySystem::load_catalog(const std::filesystem::path& root,const InventorySystem& inventory){
    auto market=load_shop(root,inventory);
    require(economy_.register_currency(market.currency_id)==ECONOMY_OK,"currency");
    currency_=market.currency_id;
    require(economy_.register_market(std::move(market))==ECONOMY_OK,"market");
}
void EconomySystem::create_merchant(const Config& config){
    merchant_wallet_=create_wallet(config.merchant_gold);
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
void EconomySystem::apply_prices(const std::filesystem::path& root,const InventorySystem& inventory,bool validate_only){
    auto market=load_shop(root,inventory);
    const auto result=validate_only?economy_.validate_config(market):economy_.apply_config(std::move(market));
    require(result==ECONOMY_OK,"市场与现有钱包币种不符");
}

uint32_t EconomySystem::trade_actor(InventorySystem& inventory,ActorId actor,uint64_t wallet,uint32_t action){
    const auto& roles=inventory.roles();
    std::string_view item;
    switch(action){
    case NAUTILUS_BUY_BERRY:
    case NAUTILUS_SELL_BERRY: item=roles.berry;break;
    case NAUTILUS_BUY_SEED: item=roles.seed;break;
    case NAUTILUS_BUY_TOOL:
        item=roles.steel_tool;
        if(inventory.owns_definition(actor,item))return NAUTILUS_TOOL_OWNED;
        break;
    default: return NAUTILUS_TRADE_REJECTED;
    }
    const uint32_t operation=action==NAUTILUS_SELL_BERRY?ECONOMY_SELL:ECONOMY_BUY;
    const ec::TradeRequest request{next_request_++,shop_id,item,operation,1,{wallet,0},{merchant_wallet_,0}};
    return inventory.trade(actor,economy_,request)?NAUTILUS_TRADE_DONE:NAUTILUS_TRADE_REJECTED;
}

nautilus_shop_state EconomySystem::shop(const InventorySystem& inventory,ActorId actor,uint64_t wallet,bool near_shop) const {
    const auto& roles=inventory.roles();
    return {balance(wallet),value(economy_.balance(merchant_wallet_)),
        value(economy_.quote(shop_id,roles.berry,ECONOMY_BUY,1)).unit_price_minor,
        value(economy_.quote(shop_id,roles.berry,ECONOMY_SELL,1)).unit_price_minor,
        value(economy_.quote(shop_id,roles.seed,ECONOMY_BUY,1)).unit_price_minor,
        value(economy_.quote(shop_id,roles.steel_tool,ECONOMY_BUY,1)).unit_price_minor,
        inventory.owned_count(actor,roles.seed),inventory.merchant_item_count(roles.berry),inventory.merchant_item_count(roles.seed),
        inventory.owns_definition(actor,roles.steel_tool)?1u:0u,inventory.worn_for(actor,0)==static_cast<uint32_t>(inventory.gear_index(roles.steel_tool)+1)?1u:0u,inventory.merchant_item_count(roles.steel_tool),
        near_shop?1u:0u,0};
}

}
