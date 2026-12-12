#pragma once

#include "nautilus/ecs/components/actor_command.hpp"
#include "gamekit/objective/objective.hpp"
#include <array>

namespace nautilus {
// 图鉴条目和位号由游戏定义，存档和客户端共用这一映射。
inline constexpr uint32_t collection_entries=NAUTILUS_FOUND_BERRY|NAUTILUS_FOUND_WOOD|NAUTILUS_FOUND_STONE|
    NAUTILUS_FOUND_RABBIT|NAUTILUS_FOUND_BEAST|NAUTILUS_FOUND_WATER|NAUTILUS_FOUND_MOUNTAIN;

// 运行壳引用本场景角色域的稳定节点，离场时先撤销运行壳。
struct CharacterState {
    uint64_t id=0;
    ActorId actor=0;
    uint64_t wallet=0;
    gamekit::objective::Discovery collection{collection_entries};
    std::array<uint64_t,NAUTILUS_QUICKSLOT_COUNT> quickslots{};
};
}
