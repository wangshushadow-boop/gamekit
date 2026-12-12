#pragma once
#include "nautilus/ecs/components/actor_abilities.hpp"
#include "nautilus/ecs/components/actor_command.hpp"
#include "nautilus/ecs/components/state_controller.hpp"
#include <cstdint>
#include <memory>

namespace nautilus {
struct ActionState {
    ActorId innate_target=0; // 自身能力独立锁定目标，由动作域维护
    uint64_t pending_item=0; // 待换装实例；同一动作组中点提交
    uint32_t stance_=NAUTILUS_WALK;
    // 仅缓存按当前身体和实际装备推导的授予关系。预测恢复后首次使用时重新绑定。
    mutable std::unique_ptr<ActorAbilities> abilities;
    StateController state;
};
}
