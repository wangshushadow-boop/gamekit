#include "nautilus/systems/session_persistence.hpp"
#include <cmath>
#include <algorithm>
#include <stdexcept>
namespace nautilus {
bool SessionPersistence::restore_inventory_and_wallets(const PlayerData& player,const PlanetProgress& world){
    // 只操作候选会话；顺序保持商店库存、玩家背包、钱包余额。
    if(!inventory_system_.restore_merchant_stock(world)||!player_assets_.restore_bags(player))return false;
    return economy_system_.restore_balances(config_,player,world);
}
PlayerData SessionPersistence::capture_player()const{
    // 保存玩家无需构造整场 NPC 快照。
    const auto& p=actors_.player().pose;const auto a=player_assets_.player_attributes();const auto e=player_assets_.shop(world_system_.near_shop());
    PlayerData out{player_id_,0,planet_id_,e.gold,p.p,p.f,a.health,world_system_.collection_mask()};
    const auto& actor=actors_.player();
    out.motion={actor.height_,actor.vertical_speed_,actor.support_offset_m,actor.control->air_jump_ready_};
    out.stamina=a.stamina;
    out.quickslots=player_assets_.quickslots();
    inventory_system_.capture(actor.id,out);
    return out;
}
PlanetProgress SessionPersistence::capture_planet(uint64_t tick)const{
    PlanetProgress out;
    const auto s=player_assets_.shop(world_system_.near_shop());out.saved_tick=tick;out.merchant_gold=s.merchant_gold;
    out.merchant_berries=s.merchant_berries;out.merchant_seeds=s.merchant_seeds;out.merchant_tool_stock=s.merchant_tool_stock;
    world_system_.capture(out);return out;
}
bool SessionPersistence::restore_split(const PlayerData& player,const PlanetProgress& world){
    const auto current=characters_.get_snapshot(actors_[0].id);
    if(tick_||player_assets_.berries()||!current||player.player_id!=player_id_||player.current_planet_id!=planet_id_||
        player.collection_mask>127||
        world.merchant_tool_stock>1||
        !valid_pose({player.p,player.f})||!std::isfinite(player.hp)||player.hp<=0||
        !world_system_.validate_progress(world))return false;
    if(!restore_inventory_and_wallets(player,world))return false;
    const auto equipped=characters_.get_snapshot(actors_[0].id);
    if(!equipped||player.hp>equipped.value.effective_attributes.max_health)return false;
    const auto delta=static_cast<float>(player.hp-equipped.value.health);
    if(double(equipped.value.health)+delta<=0||!characters_.apply_health_delta(actors_[0].id,delta))return false;
    if(player.stamina&&(*player.stamina>equipped.value.effective_attributes.max_stamina||
        !characters_.apply_stamina_delta(actors_[0].id,static_cast<float>(*player.stamina-equipped.value.stamina))))return false;
    auto& actor=actors_[0];
    actor.pose={player.p,player.f};
    actor.height_=player.motion.height_m;actor.vertical_speed_=player.motion.vertical_speed_mps;
    actor.support_offset_m=player.motion.support_offset_m;actor.control->air_jump_ready_=player.motion.air_jump_ready;
    return world_system_.restore_progress(world,player.collection_mask);
}
}
