#pragma once
#include "gamekit/ability/ability.hpp"
#include "gamekit/action/types.hpp"
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace nautilus {
// 逐招定义复用能力编号、标签和费用，动作时序与连击仍由游戏解释。
struct AttackDefinition : gamekit::ability::AbilityDefinition {
    std::string animation,next_action,moveset;
    uint32_t moveset_index=0,next_index=0; // 加载时编译的索引，0 表示未绑定
    bool heavy=false,entry=false,cancel_windup=false;
    double windup_s=0,active_s=0,recovery_s=0,damage_scale=1,impact_scale=1;
    double buffer_s=0,cancel_recovery_s=0;
    double movement_scale=0; // 普通攻击期间的主动移动倍率；不影响自动接敌和闪避
    uint32_t cancel_actions=0;
    gamekit::action::Tags granted_tags=0;
};
std::vector<AttackDefinition> load_attack_definitions(const std::filesystem::path& path);
std::vector<AttackDefinition> parse_attacks_yaml(const char* yaml);

// 动作集只描述能力语义，具体武器数值和装备归属不在这里重复保存。
enum class HitType : uint8_t { sweep, projectile, contact_charge };
struct MovesetDefinition {
    std::string id,primary,heavy;
    HitType hit_type=HitType::sweep;
    bool gather=false;
    uint32_t primary_index=0,heavy_index=0;
};
struct InnateAbility : gamekit::ability::AbilityDefinition {
    HitType hit_type=HitType::contact_charge;
    double active_s=0,recovery_s=0,contact_range_m=0,damage_scale=1,impact_scale=1;
};
}
