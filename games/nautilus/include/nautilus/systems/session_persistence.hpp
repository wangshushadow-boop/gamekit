#pragma once
#include "nautilus/systems/world_system.hpp"
namespace nautilus {
// 存档应用层：只编排各领域捕获/恢复，不重复持有业务数据。
// 恢复只作用于新建候选会话，失败时由 Universe 丢弃候选。
class SessionPersistence {
public:
    SessionPersistence(const Config& config,ActorRegistry& actors,gamekit::character::CharacterManager& characters,
        InventorySystem& inventory,EconomySystem& economy,PlayerAssetsSystem& assets,WorldSystem& world,
        uint64_t player_id,uint64_t planet_id,const uint64_t& tick)
        :config_(config),actors_(actors),characters_(characters),inventory_system_(inventory),economy_system_(economy),
         player_assets_(assets),world_system_(world),player_id_(player_id),planet_id_(planet_id),tick_(tick){}
    PlayerData capture_player()const;
    PlanetProgress capture_planet(uint64_t tick)const;
    bool restore_split(const PlayerData&,const PlanetProgress&);
private:
    bool restore_inventory_and_wallets(const PlayerData&,const PlanetProgress&);
    const Config& config_;
    ActorRegistry& actors_;
    gamekit::character::CharacterManager& characters_;
    InventorySystem& inventory_system_;
    EconomySystem& economy_system_;
    PlayerAssetsSystem& player_assets_;
    WorldSystem& world_system_;
    uint64_t player_id_,planet_id_;
    const uint64_t& tick_;
};
}
