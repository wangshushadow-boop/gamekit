#pragma once
#include "nautilus/ecs/world/actor_prediction.hpp"
namespace nautilus {
// 地表本机预测/网络投影。当前文本编码仅属于地表协议，不是共享固定步的依赖。
// 会话快照仅包含本角色可见的运动/动作状态与装备事实，不携带库存写权限或完整 Game。
struct SurfacePredictionRules {
    const Config& config;
    const WeaponSystem& weapons;
    const AbilitySystem& abilities;
    const CombatGeometry& geometry;
    ActionPolicies policies;
    StatusRules status;
    GroupRules groups;
};
// 开发阶段仅支持当前快照布局。逐字段编解码，不传输 C++ 内存布局、指针或私有世界状态。
std::string encode_surface_actor_snapshot(const ActorRuntime&,const ActionActorFacts&,
    const std::array<uint64_t,NAUTILUS_SLOT_COUNT>&,const std::array<uint32_t,NAUTILUS_SLOT_COUNT>&,
    std::span<const ActorItemFact>);
std::optional<ActorPredictionState> decode_surface_actor_snapshot(std::string_view,const SurfacePredictionRules&);
nautilus_motion_state capture_surface_motion(const ActorRuntime&) noexcept;
nautilus_actor_combat_frame sample_surface_actor_combat(const ActorRuntime&,const ActionSystem&,
    const WeaponSystem&,const CombatGeometry&,Vec3 foot) noexcept;

}
