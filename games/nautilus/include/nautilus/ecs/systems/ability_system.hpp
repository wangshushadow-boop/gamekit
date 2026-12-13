#pragma once
#include "nautilus/ecs/components/actor_abilities.hpp"
#include "nautilus/rules/ability_definitions.hpp"
#include "nautilus/rules/state_tags.hpp"
#include "nautilus/nautilus_api.h"
#include <array>
#include <map>
#include <cstdint>
#include <filesystem>
#include <string_view>
#include <vector>

namespace nautilus {
struct AbilitySelection {
    const AttackDefinition* attack=nullptr;
    const InnateAbility* innate=nullptr;
};
// 共享只读定义库：加载时校验引用、编译连击和入口索引；固定步不遍历字符串。
class AbilitySystem {
public:
    void load(const std::filesystem::path& root);
    void replace_actions(std::vector<AttackDefinition> actions);
    ActorAbilities bind(const std::string& innate_ability_id, const std::array<AttackSource,2>& attacks) const;
    uint32_t moveset_id(std::string_view id) const noexcept;
    const MovesetDefinition* moveset(uint32_t index) const noexcept;
    AbilitySelection resolve(std::string_view innate_ability_id,uint32_t moveset_index,bool heavy) const noexcept;
    const AttackDefinition* next(const AttackDefinition& action) const noexcept;
    const std::vector<AttackDefinition>& definitions()const noexcept{return actions_;}
private:
    std::vector<MovesetDefinition> movesets_;
    std::vector<AttackDefinition> actions_;
    std::map<std::string,InnateAbility,std::less<>> innate_;
    const AttackDefinition* action_at(uint32_t index) const noexcept;
};
}
