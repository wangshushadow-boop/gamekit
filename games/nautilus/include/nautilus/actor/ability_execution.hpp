#pragma once
#include "nautilus/actor/actor_command.hpp"
#include <optional>
namespace nautilus {
// 能力请求不依赖物理输入、装备槽或控制者身份；只在入口解码命令。
enum class AbilityIntent : uint8_t { activate, press, release, gather };
struct AbilityRequest {
    ActorId actor=0,target=0;
    InputChannel channel=InputChannel::primary;
    AbilityIntent intent=AbilityIntent::activate;
    bool heavy=false;
    uint32_t resource_kind=0; // 直接采集意图不复用角色目标 ID
};
inline std::optional<AbilityRequest> decode_ability_request(const ActorCommand& command)noexcept{
    const auto channel=attack_channel(command.kind);
    if(is_attack_command(command.kind))return AbilityRequest{command.actor_id,command.locked_id,channel,AbilityIntent::activate,is_heavy_command(command.kind)};
    if(command.kind==NAUTILUS_ATTACK_PRESS||command.kind==NAUTILUS_SECONDARY_ATTACK_PRESS)
        return AbilityRequest{command.actor_id,command.locked_id,channel,AbilityIntent::press,false};
    if(command.kind==NAUTILUS_ATTACK_RELEASE||command.kind==NAUTILUS_SECONDARY_ATTACK_RELEASE)
        return AbilityRequest{command.actor_id,0,channel,AbilityIntent::release,false};
    if(command.kind==NAUTILUS_GATHER_WOOD||command.kind==NAUTILUS_GATHER_STONE)
        return AbilityRequest{command.actor_id,0,InputChannel::primary,AbilityIntent::gather,false,static_cast<uint32_t>(command.kind==NAUTILUS_GATHER_WOOD?NAUTILUS_WOOD:NAUTILUS_STONE)};
    return {};
}
// 执行语义与生命周期分离；有限时长动作只有 Action Timeline 持有时钟。
enum class AbilityKind : uint8_t { none, melee, projectile, gather, contact_charge, guard, aim };
enum class AbilityPhase : uint8_t { idle, approach, prepare, windup, active, recovery, sustained, interrupted };
struct AbilityExecution {
    AbilityKind kind=AbilityKind::none;
    AbilityPhase phase=AbilityPhase::idle;
    uint32_t gear=0;
    uint64_t item=0;
    ActorId target=0;
};
struct AbilityTick {
    AbilityExecution execution;
    uint64_t serial=0; // 绑定正式动作实例，取消或替换后旧区间不可提交
    double previous=0,elapsed=0; // 正式动作的只读时间区间，不是第二份时钟
    bool active_window=false;
};
// 持续能力不占用全身时间线，记录实际装备实例和已持续时间。
struct SustainedAbility {
    AbilityKind kind=AbilityKind::none;
    uint32_t gear=0;
    uint64_t item=0;
    double age_s=0;
    bool perfect_used=false;
    void clear()noexcept{*this={};}
};
// 动作域到机制域的类型化效果；不允许机制层自行推进动作时钟。
enum class AbilityEffectKind : uint8_t { select_target, launch_projectile, gather_resource };
struct AbilityEffect {
    AbilityEffectKind kind;
    ActorId source,target=0;
    double charge=0;
    uint32_t resource_kind=0;
};
}
