#pragma once
#include "nautilus/systems/action_system.hpp"
#include "nautilus/systems/combat_geometry.hpp"
#include <string_view>
#include <span>
#include <vector>
#include "nautilus/core/profiler.hpp"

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

// 运动事实与实际物理端口；角色意图、速度规则、击退预算及闪避时钟由共享模拟器推进。
struct ActorMotionFacts {
    double walk_speed=0;
    uint32_t surface=0;
    bool physical=false;
};
struct ActorMotionPort {
    void* user=nullptr;
    ActorMotionFacts (*facts)(void*,ActorRuntime&,double)=nullptr;
    double (*ground_speed)(void*,Pose,double)=nullptr;
    void (*physical_step)(void*,ActorRuntime&,Vec3,double)=nullptr;
    // 非 Jolt 原生后端只执行实际位移，不推进动作时钟。
    void (*reference_move)(void*,ActorRuntime&,Vec3,double,double,bool,double)=nullptr;
};
struct ActorAimFacts {
    Vec3 origin{};
    std::optional<Vec3> point;
};
// 共享运动规则所需的世界只读查询。partial_world 表示缺失的目标事实必须等待权威，不能伪造许可。
struct ActorAbilityPort {
    void* user=nullptr;
    double (*foot_radius)(void*,const ActorRuntime&)=nullptr;
    std::optional<MotionTarget> (*target)(void*,const ActorRuntime&,ActorId)=nullptr;
    std::optional<ActorAimFacts> (*aim)(void*,const ActorRuntime&,const AbilityExecution&)=nullptr;
    void (*commit)(void*,ActorRuntime&,const AbilityTick&)=nullptr;
    bool partial_world=false;
};
// 起手选敌与接敌预算的唯一实现；调用方只枚举本端可知目标。
void select_motion_target(ActorRuntime&,ActorId,const Config&,const ActionSystem&,const WeaponSystem&,
                          double foot_radius,std::span<const MotionTarget>);
struct ActorSimulationPorts {
    ActorMotionPort motion;
    ActorAbilityPort ability;
    void* user=nullptr;
    // 同一排列用于动作请求及战斗结算；运动和收招按自然槽位顺序。
    size_t (*ordered_slot)(void*,size_t)=nullptr;
    // 世界级屏障只由服务端接线，不改变角色生命周期。
    void (*refresh_collision)(void*)=nullptr;
    void (*after_abilities)(void*,double)=nullptr;
    void (*before_finish)(void*,double)=nullptr;
};
// 两端唯一的受控角色固定步入口。预测用一个元素的 span，权威用完整连续数组。
// step 期间数组不能扩容或删除元素，实例重生可原位更新；每阶段重新检查资格。
// 阶段级函数仅用于独立组件回归，运行端不得自行拼接完整固定步。
class ActorSimulation {
public:
    void step(std::span<ActorRuntime> actors,ActionSystem& actions,const ActorSimulationPorts& ports,Profiler* profiler=nullptr);
    static bool eligible(const ActorRuntime& actor) noexcept;
    static bool advance_motion(ActorRuntime& actor,ActionSystem& actions,const ActorMotionPort& port,const ActorAbilityPort& world={});
    static void advance_weapon(ActorRuntime& actor,ActionSystem& actions,const ActorAbilityPort& port,bool approaching);
private:
    std::vector<uint8_t> approaching_; // 实际移动反馈，供同 tick 能力阶段消费。
};
}
