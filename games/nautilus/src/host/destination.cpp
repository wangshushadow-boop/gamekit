#include "nautilus/game_host.hpp"
#include "nautilus/world_services.hpp"

namespace nautilus {
std::optional<InstanceAddress> GameHost::destination(uint64_t universe,uint64_t planet,uint64_t instance,uint64_t player)const{
    const auto target=business::simulation::scene_travel::select_destination(
        directory_,online_,universe,planet,instance,player,rules_.config().line_capacity);
    if(!target)return {};
    // 登录选线时还没有在线绑定。旅行则以宿主持有的当前地址复核。
    const auto current=online_.find(player);
    if(current!=online_.end()&&current->second.address!=*target){
        const auto battle=services_->active_contest(player);
        if(battle&&battle->response_id)return {};
        if(!rules_.can_travel(directory_,current->second.address,*target))return {};
        // 个人星图的按星球寻址和按分线寻址都要核对登陆许可。攻击方另走战局登陆。
        const auto body=directory_.mounts().at(target->instance_id).planet_id;
        if(body&&directory_.owner(body)&&!services_->access(player,body,WorldServices::Action::land).allowed)return {};
    }
    return target;
}
}
