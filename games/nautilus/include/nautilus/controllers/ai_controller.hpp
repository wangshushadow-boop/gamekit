#pragma once
#include "nautilus/actor/actor_command.hpp"
namespace nautilus {
// AI 将决策转换为与玩家相同的命令值；目标以实例 ID 表示。
class AIController {
public:
    static ActorCommand attack(ActorId actor,ActorId target) noexcept{return {NAUTILUS_PRIMARY_ACTION,target,{},actor};}
    static ActorCommand move(ActorId actor,std::optional<Vec3> direction={}){return ActorCommand::move(actor,direction);}
};
}
