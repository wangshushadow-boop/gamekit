#pragma once
#include "nautilus/systems/action_system.hpp"
#include "nautilus/systems/combat_geometry.hpp"
#include <string_view>
#include <unordered_map>

namespace nautilus {
// 会话快照仅包含本角色可见的运动/动作状态与装备事实，不携带库存写权限或完整 Game。
struct ActorItemFact {
    uint64_t id=0;
    uint32_t gear=0,slot=0;
};
struct ActorSimulationRules {
    const Config& config;
    const WeaponSystem& weapons;
    const AbilitySystem& abilities;
    const CombatGeometry& geometry;
    ActionPolicies policies;
    StatusRules status;
    GroupRules groups;
};
struct ActorSimulationState {
    ActorRuntime actor;
    ActionActorFacts facts;
    std::array<uint64_t,NAUTILUS_SLOT_COUNT> worn_items{};
    std::array<uint32_t,NAUTILUS_SLOT_COUNT> worn_gears{};
    std::vector<ActorItemFact> items;
};
// 开发阶段仅支持当前快照布局。逐字段编解码，不传输 C++ 内存布局、指针或私有世界状态。
std::string encode_actor_simulation(const ActorRuntime&,const ActionActorFacts&,
    const std::array<uint64_t,NAUTILUS_SLOT_COUNT>&,const std::array<uint32_t,NAUTILUS_SLOT_COUNT>&,
    std::span<const ActorItemFact>);
std::optional<ActorSimulationState> decode_actor_simulation(std::string_view,const ActorSimulationRules&);
nautilus_motion_state capture_motion_state(const ActorRuntime&) noexcept;
nautilus_actor_combat_frame sample_actor_combat(const ActorRuntime&,const ActionSystem&,
    const WeaponSystem&,const CombatGeometry&,Vec3 foot) noexcept;

// 已知击退来自权威状态；只有服务端产生新的命中或击退。两端消费相同的固定步区间。
struct ForcedMotionSlice {double distance=0,seconds=0;};
inline ForcedMotionSlice consume_forced_motion(StatusState& status,double dt) noexcept {
    if(status.push_remaining_s<=1e-9||status.push_remaining_m<=1e-9)return {};
    const double slice=std::min(dt,status.push_remaining_s);
    const double distance=status.push_remaining_m*slice/status.push_remaining_s;
    status.push_remaining_m=std::max(0.,status.push_remaining_m-distance);
    status.push_remaining_s=std::max(0.,status.push_remaining_s-slice);
    return {distance,slice};
}
// 人形 Jolt 固定步：共享动作状态、速度、已知强制位移、切向位移与碰撞提交。
template<class GroundSpeed,class Step>
void step_actor_physical(ActorRuntime& actor,ActionSystem& actions,const MotionIntent& intent,double dt,
                         GroundSpeed&& ground_speed,Step&& step){
    const auto before=actor.pose.p;
    const auto push=consume_forced_motion(actor.status,dt);
    Vec3 delta{};
    if(push.seconds>0){
        const auto dir=toward(actor.pose.p,actor.status.push_direction);
        delta=scale(dir,ground_speed({actor.pose.p,dir},push.distance/push.seconds)*push.seconds);
        actor.status.push_direction=dir;
    }
    auto dodge=actions.begin_dodge_step(actor,dt);
    step_physical_motion(actor,actor.control->walk_forward_,intent,dodge,dt,delta,ground_speed,step);
    if(push.seconds>0)actor.status.push_direction=transport_tangent(before,actor.pose.p,actor.status.push_direction);
    if(dodge.command)actor.control->dodge_direction_=dodge.direction;
}
}
