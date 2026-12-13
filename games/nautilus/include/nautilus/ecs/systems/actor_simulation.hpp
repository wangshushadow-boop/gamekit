#pragma once
#include "nautilus/ecs/world/actor_world.hpp"
#include "nautilus/ecs/systems/action_system.hpp"
#include "nautilus/ecs/systems/combat_geometry.hpp"
#include "nautilus/ecs/systems/system_access.hpp"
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
    // 步前只读采样一次，必须返回全部槽位的排列。动作请求和战斗结算共用它。
    size_t (*ordered_slot)(void*,size_t)=nullptr;
    // 世界级屏障只由服务端接线，不改变角色生命周期。
    void (*refresh_collision)(void*)=nullptr;
    void (*after_abilities)(void*,double)=nullptr;
    void (*before_finish)(void*,double)=nullptr;
    void (*collect_lightweight_intents)(void*,double)=nullptr;
    void (*respawn)(void*,ActorId)=nullptr;
    void (*collect_weapon_intents)(void*)=nullptr;
};
// 两端共用固定步。指定角色时仅推进该槽位，其他角色仍可作为查询目标。
// 固定步内角色结构保持稳定，重生只传递编号，返回场景后统一提交。
// 阶段级函数仅用于独立组件回归，运行端不得自行拼接完整固定步。
class ActorSimulation {
public:
    void step(ActorWorld& actors,ActionSystem& actions,const ActorSimulationPorts& ports,
        Profiler* profiler=nullptr,std::optional<ActorId> only={});
    static bool advance_motion(ActorRuntime&,ActionSystem&,const ActorMotionPort&,const ActorWorldQuery&);
    static void advance_weapon(ActorRuntime& actor,ActionSystem& actions,const ActorWorldQuery& world,const ActorEffectPort& effects,bool approaching);
private:
    struct Step;
    static bool apply_motion(ActorRuntime&,ActionSystem&,const ActorMotionPort&,const ActorWorldQuery&,ActorMotionFacts);
    ActorStepExchange exchange_;
    std::vector<size_t> order_;
    std::vector<uint8_t> seen_;
};
}
