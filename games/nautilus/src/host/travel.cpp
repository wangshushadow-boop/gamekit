#include "nautilus/game_host.hpp"

namespace nautilus {
std::optional<GameHost::Binding> GameHost::move_player(Binding binding,InstanceAddress destination){
    if(!current(binding)||!rules_.can_travel(directory_,binding.address,destination))return {};
    if(binding.address==destination){
        if(instance_busy(destination.instance_id))return {};
        return binding;
    }
    const bool local=local_&&local_->player_id==binding.player_id;
    if(generation_==UINT64_MAX||(local&&directory_.kind(destination.instance_id)!=SceneKind::surface))return {};
    const auto previous=binding.address.instance_id;
    const auto session=scenes_.transfer(binding,destination,local);
    if(!session)return {};
    // 目标已接管实体。同步替换宿主路由和本地视图，旧绑定立即失效。
    binding.address=destination;
    binding.session=*session;
    binding.generation=++generation_;
    online_.at(binding.player_id)=binding;
    if(local)local_=binding;
    scenes_.sleep_if_idle(previous);
    return binding;
}

nautilus_error GameHost::travel(uint64_t planet,uint32_t action){
    if(!local_)return NAUTILUS_DENIED;
    if(action>NAUTILUS_ABANDON)return NAUTILUS_INVALID_ARGUMENT;
    const auto player=local_->player_id,universe=local_->address.universe_id;
    if(!directory_.planets().contains(planet))return NAUTILUS_UNKNOWN_PLANET;
    if(action==NAUTILUS_ABANDON)return abandon_planet(player,planet)?NAUTILUS_OK:NAUTILUS_DENIED;
    if(action==NAUTILUS_RELOCATE&&!rules_.plan_claim(directory_,player,planet))return NAUTILUS_DENIED;
    const auto target=destination(universe,planet,0,player);
    if(!target||!move_player(*local_,*target))return NAUTILUS_DENIED;
    if(action==NAUTILUS_RELOCATE&&!claim_planet(player,planet))return NAUTILUS_DENIED;
    return NAUTILUS_OK;
}
}
