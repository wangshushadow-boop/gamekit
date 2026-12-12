#include "nautilus/ecs/systems/player_assets_system.hpp"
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
    return {s.resources.at("health"),a.at("max_health"),s.resources.at("stamina"),a.at("max_stamina"),a.at("attack")+weapon_system_.base_attack(action_system_.preferred_attack_gear(actor)),a.at("defense"),a.at("movement_speed_mps"),0};
}
const PlayerInventoryView& PlayerAssetsSystem::inventory_view_for(const ActorRuntime& actor) const{
    const auto revision=inventory_revision(),gold=economy_system_.balance(actor.wallet_id()),id=actor.id;
    if(inventory_cache_revision_!=revision||inventory_cache_gold_!=gold||inventory_cache_actor_!=id){
        inventory_view_cache_=inventory_system_.view(id,gold);
        inventory_cache_revision_=revision;inventory_cache_gold_=gold;inventory_cache_actor_=id;
    }
    return inventory_view_cache_;
}
}
