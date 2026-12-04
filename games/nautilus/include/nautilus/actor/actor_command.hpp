#pragma once
#include "nautilus/sphere.hpp"
#include <cstdint>
#include <optional>
namespace nautilus {
using ActorId=uint64_t;
// 内部命令不占用公开 C ABI 编号；控制器只提交意图，不写实际位置。
inline constexpr uint32_t actor_move_command=1000;
inline constexpr uint32_t actor_switch_command=1001; // locked_id 字段用于具体物品实例
inline constexpr uint32_t npc_phase_base=1100;
struct ActorCommand {
    uint32_t kind=0;
    ActorId locked_id=0;
    std::optional<Vec3> dodge_direction{};
    ActorId actor_id=0;
    static ActorCommand move(ActorId actor,std::optional<Vec3> direction={}){
        return {actor_move_command,0,direction,actor};
    }
};
}
