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
    void (*reference_move)(void*,ActorRuntime&,Vec3,double,double,bool)=nullptr;
};
struct ActorAbilityPort {
    void* user=nullptr;
    // 提供本端世界的目标、接敌及朝向结果；返回是否仍在接敌，不推进动作时钟。
    bool (*prepare)(void*,ActorRuntime&,const AbilityExecution&,double,double)=nullptr;
    // 权威提交真实命中、投射物等效果；预测不注册。
    void (*commit)(void*,ActorRuntime&,const AbilityTick&,bool)=nullptr;
};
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
    static double advance_motion(ActorRuntime& actor,ActionSystem& actions,const ActorMotionPort& port);
    static void advance_weapon(ActorRuntime& actor,ActionSystem& actions,const ActorAbilityPort& port,double speed);
private:
    std::vector<double> speeds_; // 复用的阶段中间量，不再由 Game/预测器维护。
};
}
