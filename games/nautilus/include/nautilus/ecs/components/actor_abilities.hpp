#pragma once

#include "gamekit/ability/ability.hpp"
#include <array>
#include <cstdint>
#include <string>

namespace nautilus {
// 真实物品实例使用正常编号，空手和身体能力使用两种独立来源。
inline constexpr uint64_t body_source=UINT64_MAX, unarmed_source=UINT64_MAX-1;
struct AttackSource {
    uint32_t moveset=0;
    uint64_t source=0;
    bool operator==(const AttackSource&) const = default;
};
struct ActorAbilities {
    std::string innate_ability_id;
    std::array<AttackSource,2> attacks{};
    gamekit::ability::AbilitySet set;
};
}
