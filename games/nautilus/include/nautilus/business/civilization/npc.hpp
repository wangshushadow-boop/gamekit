#pragma once

#include "nautilus/geometry.hpp"
#include <cstdint>

namespace YAML { class Node; }
namespace nautilus::business::civilization::npc {

enum class Duty : uint32_t { work=1,reinforcement,boss };

// 岗位以居民和周期标识，增援以响应编号标识，首领以事件和轮次标识。
struct Order {
    Duty duty;
    uint64_t id,round=0,target=0; // target 为设施或涉事玩家，首领自主选敌。
    uint32_t count=1,level=1,strength=1;
    uint32_t region_id=0,entrance=0;
    bool operator==(const Order&)const=default;
    bool valid()const;
    const char* definition()const;
    YAML::Node save()const;
    static Order restore(const YAML::Node&);
};

enum class Behavior { idle,approach,work,guard,engage };
struct IntentView {
    Behavior behavior;
    uint64_t target;
    Vec3 movement;
    uint64_t tick;
};
// 目标只取本场景上一步的观测值。攻击资格仍由动作和战斗系统逐次复核。
IntentView choose_intent(const Order&,Vec3 position,const Vec3* goal,double radius,bool can_attack,uint64_t tick);

} // namespace nautilus::business::civilization::npc
