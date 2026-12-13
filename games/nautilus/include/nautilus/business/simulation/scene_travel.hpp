#pragma once

#include "nautilus/business/simulation/world_directory.hpp"
#include "nautilus/scene_message.hpp"
#include <span>

namespace nautilus::business::simulation::scene_travel {

using OnlineBindings=std::map<uint64_t,InstanceBinding>;

bool has_capacity(const OnlineBindings& online,InstanceAddress destination,uint32_t capacity,size_t arrivals=1);
std::optional<InstanceAddress> select_destination(const WorldDirectory& directory,const OnlineBindings& online,
    uint64_t universe,uint64_t planet,uint64_t instance,uint64_t player,uint32_t capacity);

struct SceneView {
    InstanceAddress address;
    uint32_t capacity;
    bool busy;
};

// 计划持有源绑定和对应实体编号，不保留场景引用或角色资产。
struct TransferPlan {
    std::vector<InstanceBinding> members;
    std::vector<EntityId> entities;
    InstanceAddress destination;
    uint64_t local_player=0;
    bool operator==(const TransferPlan&)const=default;
};

std::optional<TransferPlan> plan_transfer(const WorldDirectory& directory,const OnlineBindings& online,
    std::span<const InstanceBinding> members,SceneView destination,bool admitted,
    const std::optional<InstanceBinding>& local);

} // namespace nautilus::business::simulation::scene_travel
