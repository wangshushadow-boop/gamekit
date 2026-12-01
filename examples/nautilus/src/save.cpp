#include "nautilus/nautilus_game.hpp"
#include <cmath>
#include <algorithm>
namespace nautilus {
nautilus_save_header Game::save() const {
    const auto p=snapshot();
    return {p.actors[0].p,p.actors[0].f,p.actors[0].hp,p.friendship,1,p.berries,p.bush_count,0};
}
bool Game::restore_initial(const nautilus_save_header& s,std::span<const nautilus_bush> bushes){
    const auto current=characters_.get_snapshot(actors_[0].id);
    if(tick_||berries()||!current||s.version!=1||s.reserved||s.bush_count!=bushes.size()||
       bushes.empty()||bushes.size()>4096||s.friendship>9007199254740991ULL||!valid_pose({s.p,s.f})||
       !std::isfinite(s.hp)||s.hp<=0||s.hp>current.value.effective_attributes.max_health)return false;
    const auto delta=static_cast<float>(s.hp-current.value.health);
    if(double(current.value.health)+delta<=0)return false;
    for(const auto& b:bushes)
        if(!valid_unit(b.p)||water_at(b.p)||!std::isfinite(b.ready)||b.ready<0||b.ready>config_.regrow)return false;
    std::vector<nautilus_bush> copy(bushes.begin(),bushes.end());
    if(s.berries&&!add_berry(s.berries))return false;
    if(!characters_.apply_health_delta(actors_[0].id,delta))return false;
    actors_[0].pose={s.p,s.f};friendship_=s.friendship;bushes_=std::move(copy);
    return true;
}
nautilus_save_v2_header Game::save_v2() const{
    const auto state=shop();auto base=save();base.version=2;
    return {base,state.gold,state.merchant_gold,state.seeds,state.merchant_berries,state.merchant_seeds,state.tool_owned,state.tool_equipped,0};
}
bool Game::restore_shop(const nautilus_save_v2_header& s){
    using E=gamekit::inventory::InventoryError;
    const auto total=config_.player_gold+config_.merchant_gold;
    if(s.base.version!=2||s.reserved||s.gold>total||s.merchant_gold!=total-s.gold||
       s.tool_owned>1||s.tool_equipped>s.tool_owned)return false;
    // 只在 C API 候选世界中执行，任何失败均不替换当前会话。
    if(s.seeds&&inventory_.add(bag_,"nautilus_seed",s.seeds)!=E::none)return false;
    auto replace_stock=[&](std::string_view item,uint32_t count){
        const auto old=inventory_.get_snapshot(merchant_bag_);
        if(!old)return false;
        for(const auto& row:old.value.items)if(row.definition_id==item)
            if(inventory_.remove(merchant_bag_,row.id,row.quantity)!=E::none)return false;
        return !count||inventory_.add(merchant_bag_,item,count)==E::none;
    };
    // 先清空两类库存，避免恢复过程中暂时超出容量。
    if(!replace_stock("nautilus_berry",0)||!replace_stock("nautilus_seed",0)||!replace_stock("nautilus_steel_tool",0))return false;
    if(!replace_stock("nautilus_berry",s.merchant_berries)||!replace_stock("nautilus_seed",s.merchant_seeds)||
       !replace_stock("nautilus_steel_tool",s.tool_owned?0:1))return false;
    if(s.tool_owned&&inventory_.add(tool_bag_,"nautilus_steel_tool",1)!=E::none)return false;
    if(s.tool_equipped){equip_tool();if(!upgraded_)return false;}
    if(s.gold>config_.player_gold){
        if(economy_.transfer(next_request_++,merchant_wallet_,player_wallet_,s.gold-config_.player_gold)!=ECONOMY_OK)return false;
    }else if(s.gold<config_.player_gold){
        if(economy_.transfer(next_request_++,player_wallet_,merchant_wallet_,config_.player_gold-s.gold)!=ECONOMY_OK)return false;
    }
    return true;
}
}
