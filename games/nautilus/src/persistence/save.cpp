#include "nautilus/ecs/systems/session_persistence.hpp"
#include "nautilus/rules/nautilus_config.hpp"
#include <cmath>
#include <algorithm>
#include <stdexcept>
namespace nautilus {
PlanetProgress SessionPersistence::capture_planet(uint64_t tick)const{
    PlanetProgress out;
    out.saved_tick=tick;out.merchant_gold=economy_system_.merchant_gold();
    out.merchant_berries=inventory_system_.merchant_item_count(inventory_system_.roles().berry);
    out.merchant_seeds=inventory_system_.merchant_item_count(inventory_system_.roles().seed);
    out.merchant_tool_stock=inventory_system_.merchant_item_count(inventory_system_.roles().steel_tool);
    world_system_.capture(out);return out;
}
bool SessionPersistence::restore_planet(const PlanetProgress& world){
    if(tick_||world.merchant_tool_stock>1||!world_system_.validate_progress(world))return false;
    if(!inventory_system_.restore_merchant_stock(world))return false;
    economy_system_.restore_merchant_gold(world.merchant_gold);
    return world_system_.restore_progress(world);
}
}
