#pragma once
#include "nautilus/sphere.hpp"
#include <cstdint>
#include <optional>
namespace nautilus {
using ActorId=uint64_t;
// 输入通道不代表装备槽；同一通道可由任意手持装备提供能力。
enum class InputChannel : uint8_t { primary, secondary };
inline constexpr bool hold_reached(double elapsed,double threshold) noexcept{return elapsed+1e-9>=threshold;}
inline constexpr uint32_t input_flag(InputChannel channel)noexcept{return channel==InputChannel::primary?NAUTILUS_INPUT_PRIMARY:NAUTILUS_INPUT_SECONDARY;}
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
inline constexpr uint32_t actor_move_command=1000;
inline constexpr uint32_t actor_switch_command=1001; // locked_id 字段用于具体物品实例
inline constexpr uint32_t actor_cancel_ability_command=1002; // 内部取消尚未提交的蓄力
inline constexpr uint32_t npc_phase_base=1100;
struct ActorCommand {
    uint32_t kind=0;
    ActorId locked_id=0;
    std::optional<Vec3> dodge_direction{};
    ActorId actor_id=0;
    uint64_t source_item=0; // 缓存攻击绑定具体装备实例，避免换装后执行旧输入
    static ActorCommand move(ActorId actor,std::optional<Vec3> direction={}){
        return {actor_move_command,0,direction,actor};
    }
};
}
