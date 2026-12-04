#include "nautilus/nautilus_game.hpp"
#include <algorithm>
#include <limits>
#include <stdexcept>
#include <string_view>
namespace nautilus {
namespace {
template<class T> auto checked(T result){
    if(!result)throw std::runtime_error("玩家快照读取失败");
    return std::move(result.value);
}
}
nautilus_player_attributes Game::player_attributes() const{
    const auto s=checked(characters_.get_snapshot(actors_[0].id));
    const auto& a=s.effective_attributes;
    return {s.health,a.max_health,s.stamina,a.max_stamina,a.attack,a.defense,a.movement_speed_mps,0};
}
PlayerInventoryView Game::player_inventory() const{
    return inventory_system_.view(actors_[0].id,economy_system_.player_gold());
}
}
