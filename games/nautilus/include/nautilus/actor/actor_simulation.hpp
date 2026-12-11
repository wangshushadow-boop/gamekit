#pragma once
#include "nautilus/systems/action_system.hpp"
#include "nautilus/systems/combat_geometry.hpp"
#include "nautilus/actor/world_query.hpp"
#include <string_view>
#include <span>
#include <vector>
#include "nautilus/core/profiler.hpp"

namespace nautilus {
// 事实读取无副作用；场景只按需提供物理能力。无 submit 时不推进物理。
struct ActorMotionFacts {double walk_speed=0,environment_scale=1;};
struct ActorMotionPort {
    void* user=nullptr;
    ActorMotionFacts (*facts)(void*,const ActorRuntime&)=nullptr;
    double (*adjust_speed)(void*,Pose,double)=nullptr;
    bool (*submit)(void*,ActorRuntime&,const MotionStep&,double)=nullptr;
};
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
// 两端唯一的角色固定步入口。预测用一个元素的 span，权威用完整连续数组。
// step 期间数组不能扩容或删除元素，实例重生可原位更新；每阶段重新检查资格。
// 阶段级函数仅用于独立组件回归，运行端不得自行拼接完整固定步。
class ActorSimulation {
public:
    void step(std::span<ActorRuntime> actors,ActionSystem& actions,const ActorSimulationPorts& ports,Profiler* profiler=nullptr);
    static void advance_weapon(ActorRuntime& actor,ActionSystem& actions,const ActorWorldQuery& world,const ActorEffectPort& effects,bool approaching);
private:
    std::vector<uint8_t> approaching_; // 实际移动反馈，供同 tick 能力阶段消费。
};
}
