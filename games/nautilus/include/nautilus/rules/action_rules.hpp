#pragma once
#include "gamekit/action/policy.hpp"
#include <cstdint>
#include <filesystem>

namespace nautilus {
// 移动域不占用时间线；全身动作和装备组拥有独立时钟，但默认互斥。
enum class ActionGroup : uint8_t { none,body,equipment };
struct ActionRule : gamekit::action::Policy {
    gamekit::action::Tags granted_tags=0;
    ActionGroup group=ActionGroup::body;
};
struct ActionPolicies {
    ActionRule attack,evade,jump,charge,weapon_switch,guard,sprint,air_jump;
};
ActionPolicies load_action_policies(const std::filesystem::path& path);
struct GroupRules {
    bool body_equipment_exclusive=true;
};
GroupRules load_group_rules(const std::filesystem::path& path);
struct StatusRules {
    bool guard_stun_interrupts=true;
    bool hit_stun_pauses=true;
};
StatusRules load_status_rules(const std::filesystem::path& path);
}
