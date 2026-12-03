#include "nautilus/nautilus_game.hpp"
#include <cmath>
#include <algorithm>
#include <stdexcept>
namespace nautilus {
bool Game::restore_inventory_and_wallets(const PlayerData& player,const PlanetProgress& world){
    using E=gamekit::inventory::InventoryError;
    // 玩家资产与当地商店分别恢复，所有修改仅发生于候选 Game。
    auto replace_stock=[&](std::string_view item,uint32_t count){
        const auto old=inventory_.get_snapshot(merchant_bag_);
        if(!old)return false;
        for(const auto& row:old.value.items)if(row.definition_id==item)
            if(inventory_.remove(merchant_bag_,row.id,row.quantity)!=E::none)return false;
        return !count||inventory_.add(merchant_bag_,item,count)==E::none;
    };
    // 先清空两类库存，避免恢复过程中暂时超出容量。
    if(!replace_stock("nautilus_berry",0)||!replace_stock("nautilus_seed",0)||!replace_stock("nautilus_steel_tool",0))return false;
    if(!replace_stock("nautilus_berry",world.merchant_berries)||!replace_stock("nautilus_seed",world.merchant_seeds)||
       !replace_stock("nautilus_steel_tool",world.merchant_tool_stock))return false;
    if(!restore_bags(player))return false;
    auto set_balance=[&](uint64_t wallet,uint64_t initial,uint64_t desired){
        if(desired>initial)return economy_.deposit(next_request_++,wallet,desired-initial)==ECONOMY_OK;
        if(desired<initial)return economy_.withdraw(next_request_++,wallet,initial-desired)==ECONOMY_OK;
        return true;
    };
    return set_balance(player_wallet_,config_.player_gold,player.gold)&&set_balance(merchant_wallet_,config_.merchant_gold,world.merchant_gold);
}
PlayerData Game::capture_player()const{
    const auto p=snapshot();const auto e=shop();
    PlayerData out{player_id_,0,planet_id_,e.gold,p.actors[0].p,p.actors[0].f,p.actors[0].hp,equipment_mask(),collection_mask_};
    out.bag_names=bag_names_;out.quickslots=quickslots_;
    for(uint32_t bag=0;bag<bags_.size();++bag){
        const auto state=inventory_.get_snapshot(bags_[bag]);
        if(!state)throw std::runtime_error("capture bag");
        for(const auto& row:state.value.items)out.stacks.push_back({row.definition_id,row.quantity,bag,row.slot_index});
    }
    return out;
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
    const auto current=characters_.get_snapshot(actors_[0].id);
    if(tick_||berries()||!current||player.player_id!=player_id_||player.current_planet_id!=planet_id_||
        player.collection_mask>127||
        world.merchant_tool_stock>1||world.friendship>9007199254740991ULL||
        !valid_pose({player.p,player.f})||!std::isfinite(player.hp)||player.hp<=0||
        player.hp>current.value.effective_attributes.max_health||world.bushes.empty()||world.bushes.size()>4096||
        world.buildings.size()>128)return false;
    const auto delta=static_cast<float>(player.hp-current.value.health);
    if(double(current.value.health)+delta<=0)return false;
    for(const auto& b:world.bushes)
        if(!valid_unit(b.p)||water_at(b.p)||!std::isfinite(b.ready)||b.ready<0||b.ready>config_.regrow)return false;
    for(auto ready:world.resource_ready)if(!std::isfinite(ready)||ready<0||ready>config_.resource_regrow_s)return false;
    if(!restore_inventory_and_wallets(player,world)||!characters_.apply_health_delta(actors_[0].id,delta))return false;
    for(size_t i=0;i<player.quickslots.size();++i){
        const auto gear=player.quickslots[i];
        if(gear&&std::find(quickslots_.begin(),quickslots_.end(),gear)!=quickslots_.end())return false;
        if(bind_quickslot(i,gear)!=NAUTILUS_OK)return false;
    }
    actors_[0].pose={player.p,player.f};friendship_=world.friendship;bushes_=world.bushes;
    if(!restore_buildings(world))return false;
    for(size_t i=0;i<resources_.size();++i)resources_[i].ready=world.resource_ready[i];
    collection_mask_=player.collection_mask;return true;
}
}
