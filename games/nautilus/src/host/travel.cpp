#include "nautilus/game_host.hpp"

namespace nautilus {
std::optional<GameHost::Binding> GameHost::move_player(Binding binding,InstanceAddress destination){
    if(!current(binding))return {};
    if(binding.address==destination){
        if(instance_busy(destination.instance_id)||!rules_.can_travel(directory_,binding.address,destination))return {};
        return binding;
    }
    if(generation_==UINT64_MAX)return {};
    const auto plan=scenes_.plan_transfer(binding,destination,local_==binding);
    if(!plan)return {};
    const bool sleeping=!scenes_.active(destination.instance_id);
    try{
        if(sleeping&&!scenes_.activate(destination))return {};
    }catch(const std::runtime_error&){return {};}

    // 装配目标后复核会话与代次。失败时只收回本次唤醒的空实例。
    std::optional<uint64_t> session;
    if(current(plan->source)&&generation_!=UINT64_MAX&&plan->local==(local_==plan->source))
        session=scenes_.commit_transfer(*plan);
    if(!session){
        if(sleeping)scenes_.sleep_if_idle(destination.instance_id);
        return {};
    }
    const auto previous=binding.address.instance_id;
    // 目标已接管实体。同步替换宿主路由和本地视图，旧绑定立即失效。
    binding.address=destination;
    binding.session=*session;
    binding.generation=++generation_;
    online_.at(binding.player_id)=binding;
    if(plan->local)local_=binding;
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
