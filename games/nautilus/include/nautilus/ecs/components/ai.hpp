#pragma once
#include "gamekit/perception_memory/perception_memory.hpp"
#include "nautilus/ecs/components/actor_command.hpp"
#include <cstdint>
#include <optional>
#include <vector>

namespace nautilus {
// 感知记忆维护目击信息，游戏记录追击与局部搜索的进度。
struct PursuitMemory {
    gamekit::perception_memory::Memory<Pose> sight;
    bool retaliating=false;
    std::optional<uint64_t> started;
    std::optional<uint64_t> blocked_since;
    Vec3 goal{},progress{};
    uint64_t progress_tick=0;
    unsigned probe=0;
};

struct AIState {
    ActorId target_id=0; // 决策目标，能力实例独立锁定目标
    PursuitMemory pursuit;
    ActorId last_enemy=0;
    const char* disengage_reason=""; // 静态调试文本，归巢后仍可查看
    void record_disengage(const char* reason) noexcept{
        if(target_id){last_enemy=target_id;disengage_reason=reason;}
    }

    // 低频感知缓存只引用实体编号，使用时在当前场景重新定位。
    bool perceived=false,goal_valid=false,player_visible=false;
    uint32_t action=0;
    std::optional<EntityId> food;
    ActorId follow=0,observed_player=0;
    uint64_t threat_tick=0,notice_tick=0,roam_tick=0;
    Vec3 roam_goal{};

    // 库存持有装备实例，动作域推进能力时钟，AI 只保留候选、意图与决策冷却。
    std::vector<uint64_t> weapon_items;
    double hold_goal_s=0;
    uint64_t last_switch_tick=0,last_defense_tick=0,retreat_since_tick=0;
};
}
