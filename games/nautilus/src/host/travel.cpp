#include "nautilus/game_host.hpp"
#include "nautilus/world_services.hpp"

namespace nautilus {
std::optional<GameHost::Binding> GameHost::move_player(Binding binding,InstanceAddress destination){
    auto moved=move_group({&binding,1},destination);
    if(!moved)return {};
    return moved->front();
}

std::optional<std::vector<GameHost::Binding>> GameHost::move_group(
    std::span<const Binding> members,InstanceAddress destination){
    for(const auto& who:members){
        if(services_->vehicles_.aboard(who.character_id))return {};
        // 私星战局只走已核准的航行和撤离路径。星图、队伍和返家都不能跳过登陆与警情处理。
        const auto battle=services_->active_contest(who.player_id);
        if(battle&&battle->response_id&&destination!=who.address)return {};
    }
    return transfer_group(members,destination);
}
std::optional<std::vector<GameHost::Binding>> GameHost::transfer_group(
    std::span<const Binding> members,InstanceAddress destination){
    if(members.empty())return {};
    const auto from=members.front().address;
    auto prepare=[&]()->std::optional<SceneManager::TransferPlan>{
        if(instance_busy(from.instance_id)||!scenes_.active(from.instance_id))return {};
        if(from!=destination&&members.size()>UINT64_MAX-generation_)return {};
        return business::simulation::scene_travel::plan_transfer(directory_,online_,members,
            {destination,rules_.config().line_capacity,instance_busy(destination.instance_id)},
            rules_.can_travel(directory_,from,destination),local_);
    };
    auto plan=prepare();
    if(!plan)return {};
    if(from==destination){
        for(const auto& member:members)if(!current(member))return {};
        return std::move(plan->members);
    }

    // 装配目标后再核对全组绑定、容量与写权限，失败只收回本次唤醒的空实例。
    const bool sleeping=!scenes_.active(destination.instance_id);
    if(sleeping){
        try{
            if(!scenes_.activate(destination))return {};
        }catch(const std::runtime_error&){return {};}
    }
    std::optional<std::vector<Binding>> moved;
    if(!sleeping||prepare()==plan)moved=scenes_.commit_transfer(*plan);
    if(!moved){
        if(sleeping)scenes_.sleep_if_idle(destination.instance_id);
        return {};
    }
    // 目标已接管整组实体。同步替换宿主路由和本地视图，旧绑定立即失效。
    for(auto& binding:*moved){
        binding.generation=++generation_;
        online_.at(binding.player_id)=binding;
        if(plan->local_player==binding.player_id)local_=binding;
    }
    scenes_.sleep_if_idle(from.instance_id);
    return moved;
}

nautilus_error GameHost::travel(uint64_t planet,uint32_t action){
    if(!local_)return NAUTILUS_DENIED;
    if(action>NAUTILUS_ABANDON)return NAUTILUS_INVALID_ARGUMENT;
    const auto player=local_->player_id,universe=local_->address.universe_id;
    if(!directory_.planets().contains(planet))return NAUTILUS_UNKNOWN_PLANET;
    if(action==NAUTILUS_ABANDON)return abandon_planet(player,planet)?NAUTILUS_OK:NAUTILUS_DENIED;
    if(action==NAUTILUS_RELOCATE){
        const auto previous=rules_.plan_claim(directory_,player,planet);
        if(!previous||(*previous&&(services_->law_enforcement_.under_attack(*previous)||
                                   services_->planetary_engineering_.references_planet(*previous))))return NAUTILUS_DENIED;
    }
    const auto target=destination(universe,planet,0,player);
    if(!target||!move_player(*local_,*target))return NAUTILUS_DENIED;
    if(action==NAUTILUS_RELOCATE&&!claim_planet(player,planet))return NAUTILUS_DENIED;
    return NAUTILUS_OK;
}
}
