#pragma once

#include "nautilus/ecs/components/actor_command.hpp"
#include "nautilus/business/civilization/npc.hpp"
#include <memory>
#include <algorithm>
#include <cstdint>

namespace nautilus {
// 出生锚点和再生成规则随场景实例存在，不写入持久角色档案。
struct SpawnState {
    Pose nest;
    bool companion=false;
    bool random_spawn=false;
    std::shared_ptr<const business::civilization::npc::Order> order;
};

struct BehaviorState {
    uint32_t mode=NAUTILUS_IDLE;
    double remaining_s=0;
    void advance(double dt) noexcept {remaining_s=std::max(0.,remaining_s-dt);}
};

struct ScheduleState {
    uint8_t simulation_lod=0;
    uint32_t idle_steps=0;
    uint64_t last_decision_tick=0,last_perception_tick=0;
};
}
