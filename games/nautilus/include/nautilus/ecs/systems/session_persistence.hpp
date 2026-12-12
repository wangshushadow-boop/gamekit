#pragma once
#include "nautilus/ecs/systems/world_system.hpp"
namespace nautilus {
// 场景存档只编排场景进度，不拥有任何玩家或玩家资产。
class SessionPersistence {
public:
    SessionPersistence(InventorySystem& inventory,EconomySystem& economy,WorldSystem& world,const uint64_t& tick)
        :inventory_system_(inventory),economy_system_(economy),world_system_(world),tick_(tick){}
    PlanetProgress capture_planet(uint64_t tick)const;
    bool restore_planet(const PlanetProgress&);
private:
    InventorySystem& inventory_system_;
    EconomySystem& economy_system_;
    WorldSystem& world_system_;
    const uint64_t& tick_;
};
}
