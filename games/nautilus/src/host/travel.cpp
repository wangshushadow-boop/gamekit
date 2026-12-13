#include "nautilus/game_host.hpp"
#include <algorithm>
#include <stdexcept>

namespace nautilus {
std::optional<GameHost::Binding> GameHost::move_player(uint64_t player,InstanceAddress destination){
    const auto it=online_.find(player);
    if(it==online_.end()||!move_character(it->second.character_id,destination))return {};
    return it->second;
}
bool GameHost::move_character(uint64_t character,InstanceAddress destination){
    const auto previous=residence(character);
    if(!previous||!rules_.can_travel(directory_,*previous,destination))return false;
    if(*previous==destination)return !instance_busy(destination.instance_id);
    const auto controlled=std::find_if(online_.begin(),online_.end(),[&](const auto& row){return row.second.character_id==character;});
    auto* binding=controlled==online_.end()?nullptr:&controlled->second;
    if(binding&&generation_==UINT64_MAX)return false;
    if(binding&&binding->address!=*previous)throw std::logic_error("控制关系不一致");
    const bool local=binding&&local_&&local_->player_id==binding->player_id;
    if(local&&directory_.kind(destination.instance_id)!=SceneKind::surface)return false;
    auto session=scenes_.transfer({*previous,destination,character,binding?binding->player_id:0,binding?binding->session:0,local});
    if(!session)return false;
    if(binding){
        binding->address=destination;binding->session=*session;binding->generation=++generation_;
        if(local)local_=*binding;
    }
    scenes_.sleep_if_idle(previous->instance_id);return true;
}

std::optional<GameHost::Binding> GameHost::visit_planet(uint64_t player,uint64_t universe,uint64_t planet){
    const auto target=destination(universe,planet,0,player);
    return target?move_player(player,*target):std::nullopt;
}

nautilus_error GameHost::travel(uint64_t planet,uint32_t action){
    if(!local_)return NAUTILUS_DENIED;
    if(action>NAUTILUS_ABANDON)return NAUTILUS_INVALID_ARGUMENT;
    const auto player=local_->player_id,universe=local_->address.universe_id;
    if(!directory_.planets().contains(planet))return NAUTILUS_UNKNOWN_PLANET;
    if(action==NAUTILUS_ABANDON)return abandon_planet(player,planet)?NAUTILUS_OK:NAUTILUS_DENIED;
    if(action==NAUTILUS_RELOCATE&&!rules_.plan_claim(directory_,player,planet))return NAUTILUS_DENIED;
    if(!visit_planet(player,universe,planet))return NAUTILUS_DENIED;
    if(action==NAUTILUS_RELOCATE&&!claim_planet(player,planet))return NAUTILUS_DENIED;
    return NAUTILUS_OK;
}
}
