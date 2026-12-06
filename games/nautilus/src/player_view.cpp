#include "nautilus/systems/player_assets_system.hpp"
#include <algorithm>
#include <limits>
#include <stdexcept>
#include <string_view>
#include <utility>
namespace nautilus {
namespace {
template<class T> auto checked(T result){
    if(!result)throw std::runtime_error("玩家快照读取失败");
    return std::move(result.value);
}
}
nautilus_player_attributes PlayerAssetsSystem::attributes_for(const ActorRuntime& actor) const{
    const auto s=checked(characters_.get_snapshot(actor.id));
    const auto& a=s.effective_attributes;
    return {s.health,a.max_health,s.stamina,a.max_stamina,a.attack+weapon_system_.base_attack(action_system_.preferred_attack_gear(actor)),a.defense,a.movement_speed_mps,0};
}
const PlayerInventoryView& PlayerAssetsSystem::player_inventory_view() const{
    const auto revision=inventory_revision(),gold=economy_system_.player_gold(),actor=actors_[0].id;
    if(inventory_cache_revision_!=revision||inventory_cache_gold_!=gold||inventory_cache_actor_!=actor){
        inventory_view_cache_=inventory_system_.view(actor,gold);
        inventory_cache_revision_=revision;inventory_cache_gold_=gold;inventory_cache_actor_=actor;
    }
    return inventory_view_cache_;
}
PlayerInventoryView PlayerAssetsSystem::player_inventory() const{return player_inventory_view();}
}
