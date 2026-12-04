#include "nautilus/nautilus_game.hpp"
#include <cmath>
#include <algorithm>
#include <stdexcept>
namespace nautilus {
bool Game::restore_inventory_and_wallets(const PlayerData& player,const PlanetProgress& world){
    // 只操作候选 Game；顺序保持商店库存、玩家背包、钱包余额。
    if(!inventory_system_.restore_merchant_stock(world)||!restore_bags(player))return false;
    return economy_system_.restore_balances(config_,player,world);
}
PlayerData Game::capture_player()const{
    // 保存玩家无需构造整场 NPC 快照。
    const auto& p=player_actor().pose;const auto a=player_attributes();const auto e=shop();
    PlayerData out{player_id_,0,planet_id_,e.gold,p.p,p.f,a.health,equipment_mask(),collection_mask_};
    out.quickslots=quickslots_;
    inventory_system_.capture(out);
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
    collection_mask_=player.collection_mask;rebuild_spatial();refresh_obstacles();return true;
}
}
