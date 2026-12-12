#pragma once
#include "nautilus/ecs/components/actor_command.hpp"
#include <optional>
#include <array>
namespace nautilus {
// 能力请求不依赖物理输入、装备槽或控制者身份；只在入口解码命令。
enum class AbilityIntent : uint8_t { activate, press, release, gather, cancel_prepare };
// 业务准入与传输/入队成功是不同概念；未知事实不能当作拒绝或成功。
enum class ActionRequestStatus : uint8_t { accepted=NAUTILUS_ACTION_ACCEPTED, rejected=NAUTILUS_ACTION_REJECTED, awaiting_authority=NAUTILUS_ACTION_PENDING };
struct ActionRequestResult {
    ActionRequestStatus status=ActionRequestStatus::rejected;
    constexpr ActionRequestResult()noexcept=default;
    constexpr ActionRequestResult(bool ok)noexcept:status(ok?ActionRequestStatus::accepted:ActionRequestStatus::rejected){}
    constexpr ActionRequestResult(ActionRequestStatus value)noexcept:status(value){}
    explicit constexpr operator bool()const noexcept{return status==ActionRequestStatus::accepted;}
    constexpr nautilus_error code()const noexcept{
        return status==ActionRequestStatus::accepted?NAUTILUS_OK:
            status==ActionRequestStatus::awaiting_authority?NAUTILUS_NOT_READY:NAUTILUS_DENIED;
    }
};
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
    if(command.kind==actor_cancel_ability_command)
        return AbilityRequest{command.actor_id,0,InputChannel::primary,AbilityIntent::cancel_prepare,false};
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
    bool is_weapon()const noexcept{return kind==AbilityKind::melee||kind==AbilityKind::projectile||kind==AbilityKind::gather;}
    // 持续瞄准实时跟随；准备和前摇允许修正，进入有效段后保留出手方向。
    bool tracks_direction()const noexcept{
        return kind==AbilityKind::aim||(is_weapon()&&
            (phase==AbilityPhase::prepare||phase==AbilityPhase::windup));
    }
};
// AI 读取动作域投影，不保存定义指针、不复制状态机；换装预览只改变候选装备组合。
struct AttackOption {
    uint32_t gear=0;
    uint64_t item=0;
    InputChannel channel=InputChannel::primary;
    AbilityKind kind=AbilityKind::none;
    bool heavy=false,admissible=false;
    double range_m=0,stamina_cost=0,windup_s=0,duration_s=0,hold_s=0,damage_scale=0;
};
struct GuardOption {
    uint32_t gear=0,flag=0;
    double stamina_cost=0,half_angle_deg=0;
    bool admissible=false;
};
struct AbilityOptions {
    std::array<AttackOption,4> attacks{}; // 两个通道，每通道轻击及重击
    std::array<GuardOption,2> guards{};
    bool can_evade=false,can_switch=false,can_cancel_guard=false,can_cancel_evade=false;
    double stamina=0,max_range_m=0,evade_cost=0;
    AbilityExecution execution;
    bool holding=false,awaiting_commit=false,busy=false;
    InputChannel held_channel=InputChannel::primary;
    uint64_t held_item=0;
    ActorId held_target=0;
    double held_s=0,held_range_m=0;
    // 威胁范围来自正在执行的能力，不从 NPC 自己的武器猜测。
    double threat_range_m=0;
};
struct AbilityTick {
    AbilityExecution execution;
    uint64_t serial=0; // 绑定正式动作实例，取消或替换后旧区间不可提交
    double previous=0,elapsed=0; // 正式动作的只读时间区间，不是第二份时钟
    bool active_window=false;
    bool first_active=false,last_active=false;
    struct Projectile {Vec3 origin{},direction{};std::optional<Vec3> point;double charge=1.;};
    std::optional<Projectile> projectile;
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
}
