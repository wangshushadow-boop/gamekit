#pragma once
#include "nautilus/ecs/world/actor_world.hpp"
#include "nautilus/ecs/systems/action_system.hpp"
#include "nautilus/ecs/systems/combat_geometry.hpp"
#include "nautilus/ecs/world/world_query.hpp"
#include <optional>
#include <vector>
#include "nautilus/core/profiler.hpp"

namespace nautilus {
struct ActorSimulationPorts {
    ActorMotionPort motion;
    ActorWorldQuery world;
    ActorEffectPort effects;
    void* user=nullptr;
    // 同一排列用于动作请求及战斗结算；运动和收招按自然槽位顺序。
    size_t (*ordered_slot)(void*,size_t)=nullptr;
    // 世界级屏障只由服务端接线，不改变角色生命周期。
    void (*refresh_collision)(void*)=nullptr;
    void (*after_abilities)(void*,double)=nullptr;
    void (*before_finish)(void*,double)=nullptr;
    void (*collect_lightweight_intents)(void*,double)=nullptr;
    void (*respawn)(void*,ActorRuntime&)=nullptr;
};
// 两端共用固定步。指定角色时仅推进该槽位，其他角色仍可作为查询目标。
// 固定步期间不增删角色，重生可原位替换；每阶段重新查询组件。
// 阶段级函数仅用于独立组件回归，运行端不得自行拼接完整固定步。
class ActorSimulation {
public:
    void step(ActorWorld& actors,ActionSystem& actions,const ActorSimulationPorts& ports,
        Profiler* profiler=nullptr,std::optional<ActorId> only={});
    static bool advance_motion(ActorRuntime&,ActionSystem&,const ActorMotionPort&,const ActorWorldQuery&);
    static void advance_weapon(ActorRuntime& actor,ActionSystem& actions,const ActorWorldQuery& world,const ActorEffectPort& effects,bool approaching);
private:
    std::vector<uint8_t> approaching_; // 实际移动反馈，供同 tick 能力阶段消费。
};
}
