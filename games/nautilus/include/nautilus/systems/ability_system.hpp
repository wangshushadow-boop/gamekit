#pragma once
#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>
#include "nautilus/nautilus_api.h"
#include "nautilus/actor/state_tags.hpp"

namespace nautilus {
// 一个动作定义只包含玩法时序、输入规则和表现语义，不依赖引擎对象。
struct AttackDefinition {
    std::string id,animation,next_action,moveset;
    uint32_t moveset_index=0,next_index=0; // 加载时编译的索引，0 表示未绑定
    bool heavy=false,entry=false,cancel_windup=false;
    double windup_s=0,active_s=0,recovery_s=0,stamina_cost=0,damage_scale=1,impact_scale=1;
    double buffer_s=0,cancel_recovery_s=0;
    double movement_scale=0; // 普通攻击期间的主动移动倍率；不影响自动接敌和闪避
    uint32_t cancel_actions=0;
    gamekit::action::Tags required_tags=0,blocked_tags=0,granted_tags=0;
};
std::vector<AttackDefinition> load_attack_definitions(const std::filesystem::path& path);

// 动作集只描述能力语义，具体武器数值和装备归属不在这里重复保存。
enum class HitType : uint8_t { sweep, projectile, contact_charge };
struct MovesetDefinition {
    std::string id,primary,heavy;
    HitType hit_type=HitType::sweep;
    bool gather=false;
    uint32_t primary_index=0,heavy_index=0;
};
struct InnateAbility {
    std::string id;
    HitType hit_type=HitType::contact_charge;
    double active_s=0,recovery_s=0,contact_range_m=0,damage_scale=1,impact_scale=1;
};
struct AbilitySelection {
    const AttackDefinition* attack=nullptr;
    const InnateAbility* innate=nullptr;
};
// 共享只读定义库：加载时校验引用、编译连击和入口索引；固定步不遍历字符串。
class AbilitySystem {
public:
    void load(const std::filesystem::path& root);
    void replace_actions(std::vector<AttackDefinition> actions);
    uint32_t moveset_id(std::string_view id) const noexcept;
    const MovesetDefinition* moveset(uint32_t index) const noexcept;
    AbilitySelection resolve(uint32_t actor_kind,uint32_t moveset_index,bool heavy) const noexcept;
    const AttackDefinition* next(const AttackDefinition& action) const noexcept;
    const std::vector<AttackDefinition>& definitions()const noexcept{return actions_;}
private:
    std::vector<MovesetDefinition> movesets_;
    std::vector<AttackDefinition> actions_;
    std::array<InnateAbility,3> innate_{};
    const AttackDefinition* action_at(uint32_t index) const noexcept;
};
}
