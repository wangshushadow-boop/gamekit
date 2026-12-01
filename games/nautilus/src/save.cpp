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
    const auto total=config_.player_gold+config_.merchant_gold;
    if(s.base.version!=2||s.reserved||s.gold>total||s.merchant_gold!=total-s.gold||
       s.tool_owned>1||s.tool_equipped>s.tool_owned)return false;
    return restore_shop_data(s,s.tool_owned?0u:1u);
}
bool Game::restore_shop_data(const nautilus_save_v2_header& s,uint32_t merchant_tool_stock){
    using E=gamekit::inventory::InventoryError;
    if(s.base.version!=2||s.reserved||s.tool_owned>1||s.tool_equipped>s.tool_owned||merchant_tool_stock>1)return false;
    // 只在候选世界中执行；玩家和商人各自恢复余额，不跨星球搬运商人资金。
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
       !replace_stock("nautilus_steel_tool",merchant_tool_stock))return false;
    if(s.tool_owned&&inventory_.add(tool_bag_,"nautilus_steel_tool",1)!=E::none)return false;
    if(s.tool_equipped){equip_tool();if(!upgraded_)return false;}
    auto set_balance=[&](uint64_t wallet,uint64_t initial,uint64_t desired){
        if(desired>initial)return economy_.deposit(next_request_++,wallet,desired-initial)==ECONOMY_OK;
        if(desired<initial)return economy_.withdraw(next_request_++,wallet,initial-desired)==ECONOMY_OK;
        return true;
    };
    return set_balance(player_wallet_,config_.player_gold,s.gold)&&set_balance(merchant_wallet_,config_.merchant_gold,s.merchant_gold);
}
PlayerData Game::capture_player()const{
    const auto s=save_v4();const auto& v=s.base;const auto& e=v.base;const auto& b=e.base;
    return {player_id_,0,planet_id_,e.gold,b.p,b.f,b.hp,b.berries,e.seeds,v.wood,v.stone,v.benches,v.cabins,e.tool_owned,e.tool_equipped,s.collection_mask};
}
PlanetProgress Game::capture_planet(uint64_t tick)const{
    PlanetProgress out;
    const auto s=shop();out.saved_tick=tick;out.friendship=friendship_;out.merchant_gold=s.merchant_gold;
    out.merchant_berries=s.merchant_berries;out.merchant_seeds=s.merchant_seeds;out.merchant_tool_stock=s.merchant_tool_stock;
    out.next_building_id=next_building_id_;
    for(size_t i=0;i<resources_.size();++i)out.resource_ready[i]=resources_[i].ready;
    out.bushes=bushes_;out.buildings=buildings_;return out;
}
bool Game::restore_split(const PlayerData& player,const PlanetProgress& world){
    if(player.player_id!=player_id_||player.current_planet_id!=planet_id_||player.collection_mask>127||
        world.bushes.empty()||world.bushes.size()>4096||world.buildings.size()>128)return false;
    auto v=save_v4();auto& home=v.base;auto& shop=home.base;auto& base=shop.base;
    base={player.p,player.f,player.hp,world.friendship,1,player.berries,static_cast<uint32_t>(world.bushes.size()),0};
    if(!restore_initial(base,world.bushes))return false;
    shop.gold=player.gold;shop.merchant_gold=world.merchant_gold;shop.seeds=player.seeds;
    shop.merchant_berries=world.merchant_berries;shop.merchant_seeds=world.merchant_seeds;shop.tool_owned=player.tool_owned;shop.tool_equipped=player.tool_equipped;
    base.version=2;if(!restore_shop_data(shop,world.merchant_tool_stock))return false;
    base.version=3;home.wood=player.wood;home.stone=player.stone;home.benches=player.benches;home.cabins=player.cabins;
    home.building_count=static_cast<uint32_t>(world.buildings.size());home.next_building_id=world.next_building_id;
    std::copy_n(world.resource_ready.begin(),NAUTILUS_RESOURCE_COUNT,home.resource_ready);
    if(!restore_home(home,world.buildings))return false;
    base.version=4;v.collection_mask=player.collection_mask;
    std::copy(world.resource_ready.begin()+NAUTILUS_RESOURCE_COUNT,world.resource_ready.end(),v.extra_resource_ready);
    return restore_planet(v);
}
}
