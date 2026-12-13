#include "nautilus/business/simulation/scene_travel.hpp"
#include <algorithm>
#include <set>

namespace nautilus::business::simulation::scene_travel {

bool has_capacity(const OnlineBindings& online,InstanceAddress destination,uint32_t capacity,size_t arrivals){
    if(arrivals>capacity)return false;
    auto remaining=capacity-arrivals;
    for(const auto& [player,binding]:online){
        if(binding.address!=destination)continue;
        if(!remaining)return false;
        --remaining;
    }
    return true;
}

std::optional<InstanceAddress> select_destination(const WorldDirectory& directory,const OnlineBindings& online,
    uint64_t universe,uint64_t planet,uint64_t instance,uint64_t player,uint32_t capacity){
    const auto entry=directory.lookup_destination(universe,planet,instance);
    if(!entry)return {};
    if(instance){
        if(!entry->public_access)return {};
        const InstanceAddress target{universe,instance};
        const auto current=online.find(player);
        if(current!=online.end()&&current->second.address==target)return target;
        if(!has_capacity(online,target,capacity))return {};
        return target;
    }

    // 登录与排队只读宿主绑定，避免访问工作线程正推进的实例。
    std::map<uint64_t,size_t> lines;
    for(const auto& [id,mount]:directory.mounts()){
        if(mount.universe_id==universe&&mount.planet_id==planet&&directory.kind(id)==SceneKind::surface)
            lines.emplace(id,0);
    }
    for(const auto& [who,binding]:online){
        if(binding.address.universe_id!=universe)continue;
        const auto line=lines.find(binding.address.instance_id);
        if(line==lines.end())continue;
        if(who==player)return binding.address;
        ++line->second;
    }
    // 按实例编号有序，人数相同保留编号最小的分线。
    const auto best=std::min_element(lines.begin(),lines.end(),[](const auto& a,const auto& b){
        return a.second<b.second;
    });
    if(best==lines.end()||best->second>=capacity)return {};
    return InstanceAddress{universe,best->first};
}

std::optional<TransferPlan> plan_transfer(const WorldDirectory& directory,const OnlineBindings& online,
    std::span<const InstanceBinding> members,SceneView destination,bool admitted,
    const std::optional<InstanceBinding>& local){
    if(!admitted||destination.busy||members.empty())return {};
    const auto from=members.front().address;
    const auto to=destination.address;
    if(!directory.valid_address(from)||!directory.valid_address(to))return {};
    if(from!=to&&!has_capacity(online,to,destination.capacity,members.size()))return {};
    TransferPlan plan;
    plan.destination=to;
    std::set<EntityId> seen;
    for(const auto& member:members){
        const auto current=online.find(member.player_id);
        if(member.address!=from||current==online.end()||current->second!=member)return {};
        const auto character=directory.characters().find(member.character_id);
        if(character==directory.characters().end()||!seen.insert(character->second.entity_id).second)return {};
        if(local==member){
            if(directory.kind(to.instance_id)!=SceneKind::surface)return {};
            plan.local_player=member.player_id;
        }
        plan.members.push_back(member);
        plan.entities.push_back(character->second.entity_id);
    }
    return plan;
}

} // namespace nautilus::business::simulation::scene_travel
