#pragma once
#include "nautilus/geometry.hpp"
#include "nautilus/entity_types.hpp"
#include <algorithm>
#include <cstdint>
#include <optional>
namespace nautilus {
using ActorId=EntityId;
// 输入通道不代表装备槽；同一通道可由任意手持装备提供能力。
enum class InputChannel : uint8_t { primary, secondary };
inline constexpr bool hold_reached(double elapsed,double threshold) noexcept{return elapsed+1e-9>=threshold;}
inline double attack_hold(double previous,double dt,double maximum) noexcept{return std::min(maximum,previous+dt);}
inline constexpr bool release_ready(double elapsed,bool projectile,double minimum) noexcept{return projectile||hold_reached(elapsed,minimum);}
inline constexpr bool heavy_release(double hold,double threshold,bool available) noexcept{return available&&hold_reached(hold,threshold);}
inline uint32_t preparation_stage(double hold,double threshold) noexcept {
    return hold_reached(hold,threshold)?NAUTILUS_ATTACK_CHARGE:NAUTILUS_ATTACK_PREPARE;
}
inline uint32_t swing_stage(double elapsed,double windup,double active) noexcept {
    if(elapsed<windup-1e-9)return NAUTILUS_ATTACK_WINDUP;
    return elapsed<windup+active-1e-9?NAUTILUS_ATTACK_ACTIVE:NAUTILUS_ATTACK_RECOVERY;
}
inline double preparation_pose(double elapsed,double hold,double minimum,double maximum) noexcept {
    return .85*std::clamp(elapsed/minimum,0.,1.)*std::max(.55,std::clamp(hold/maximum,0.,1.));
}
inline double release_elapsed(bool projectile,double windup,double pose) noexcept {
    return projectile?windup:windup*std::clamp(pose,0.,.85);
}
inline constexpr uint32_t input_flag(InputChannel channel)noexcept{return channel==InputChannel::primary?NAUTILUS_INPUT_PRIMARY:NAUTILUS_INPUT_SECONDARY;}
inline constexpr uint32_t aim_input(InputChannel channel) noexcept{return input_flag(channel)|NAUTILUS_INPUT_BOW_AIM;}
inline constexpr InputChannel attack_channel(uint32_t command)noexcept{
    return command==NAUTILUS_SECONDARY_ACTION||command==NAUTILUS_SECONDARY_ATTACK_PRESS||command==NAUTILUS_SECONDARY_ATTACK_RELEASE||command==NAUTILUS_SECONDARY_HEAVY_ATTACK?InputChannel::secondary:InputChannel::primary;
}
inline constexpr uint32_t attack_command(InputChannel channel,bool heavy=false)noexcept{
    return channel==InputChannel::primary?(heavy?NAUTILUS_HEAVY_ATTACK:NAUTILUS_PRIMARY_ACTION):(heavy?NAUTILUS_SECONDARY_HEAVY_ATTACK:NAUTILUS_SECONDARY_ACTION);
}
inline constexpr uint32_t attack_press_command(InputChannel channel)noexcept{return channel==InputChannel::primary?NAUTILUS_ATTACK_PRESS:NAUTILUS_SECONDARY_ATTACK_PRESS;}
inline constexpr uint32_t attack_release_command(InputChannel channel)noexcept{return channel==InputChannel::primary?NAUTILUS_ATTACK_RELEASE:NAUTILUS_SECONDARY_ATTACK_RELEASE;}
inline constexpr bool is_attack_command(uint32_t command)noexcept{return command==NAUTILUS_PRIMARY_ACTION||command==NAUTILUS_HEAVY_ATTACK||command==NAUTILUS_SECONDARY_ACTION||command==NAUTILUS_SECONDARY_HEAVY_ATTACK;}
inline constexpr bool is_heavy_command(uint32_t command)noexcept{return command==NAUTILUS_HEAVY_ATTACK||command==NAUTILUS_SECONDARY_HEAVY_ATTACK;}

// 内部命令不占用公开 C ABI 编号；控制器只提交意图，不写实际位置。
inline constexpr uint32_t actor_internal_command_base=1000;
inline constexpr uint32_t actor_switch_command=actor_internal_command_base+1; // locked_id 字段用于具体物品实例
inline constexpr uint32_t actor_cancel_ability_command=actor_internal_command_base+2; // 内部取消尚未提交的蓄力
// 输入队列和预测快照共用命令范围。套件制作和放置使用独立的建筑接口。
inline constexpr bool valid_actor_command(uint32_t kind)noexcept{
    return kind<=NAUTILUS_GATHER_STONE||(kind>=NAUTILUS_REMOVE_BUILDING&&kind<=NAUTILUS_DODGE_FORWARD)||
        (kind>=NAUTILUS_HEAVY_ATTACK&&kind<=NAUTILUS_SECONDARY_HEAVY_ATTACK)||
        kind==actor_switch_command||kind==actor_cancel_ability_command;
}
// 自身能力阶段使用动作域编号，和 NPC 行为编号无关。
inline constexpr uint32_t innate_windup_action=1100,innate_contact_action=1101,
    innate_recovery_action=1102,innate_interrupted_action=1103;
inline constexpr bool is_innate_action(uint32_t id) noexcept{
    return id>=innate_windup_action&&id<=innate_interrupted_action;
}
struct ActorCommand {
    uint32_t kind=0;
    ActorId locked_id=0;
    std::optional<Vec3> dodge_direction{};
    ActorId actor_id=0;
    uint64_t source_item=0; // 缓存攻击绑定具体装备实例，避免换装后执行旧输入
};
}
