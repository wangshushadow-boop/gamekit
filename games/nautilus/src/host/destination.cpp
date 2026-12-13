#include "nautilus/game_host.hpp"

namespace nautilus {
std::optional<InstanceAddress> GameHost::destination(uint64_t universe,uint64_t planet,uint64_t instance,uint64_t player)const{
    const auto target=business::simulation::scene_travel::select_destination(
        directory_,online_,universe,planet,instance,player,rules_.config().line_capacity);
    if(!target)return {};
    // 登录选线时还没有在线绑定。旅行则以宿主持有的当前地址复核。
    const auto current=online_.find(player);
    if(current!=online_.end()&&!rules_.can_travel(directory_,current->second.address,*target))return {};
    return target;
}
}
