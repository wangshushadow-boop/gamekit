#include "nautilus/game_host.hpp"
#include <algorithm>
#include <map>

namespace nautilus {
std::optional<InstanceAddress> GameHost::destination(uint64_t universe,uint64_t planet,uint64_t instance,uint64_t player)const{
    if(!directory_.lookup_destination(universe,planet,instance))return {};
    InstanceAddress target{universe,instance};
    if(instance){
        if(!directory_.selectable(target))return {};
    }else{
        // 只统计目标星球的地表分线，不读取工作线程持有的场景。
        std::map<uint64_t,size_t> lines;
        for(const auto& [id,mount]:directory_.mounts()){
            if(mount.universe_id==universe&&mount.planet_id==planet&&directory_.kind(id)==SceneKind::surface)
                lines.emplace(id,0);
        }
        if(lines.empty())return {};
        for(const auto& [who,binding]:online_){
            if(binding.address.universe_id!=universe)continue;
            const auto line=lines.find(binding.address.instance_id);
            if(line==lines.end())continue;
            if(who==player)return binding.address;
            ++line->second;
        }
        // 按实例编号有序，人数相同时保留编号最小的分线。
        target.instance_id=std::min_element(lines.begin(),lines.end(),[](const auto& a,const auto& b){
            return a.second<b.second;
        })->first;
    }
    // 登录选线时还没有在线绑定。旅行则以宿主持有的当前地址复核。
    const auto current=online_.find(player);
    if(current!=online_.end()&&!rules_.can_travel(directory_,current->second.address,target))return {};
    return target;
}
}
