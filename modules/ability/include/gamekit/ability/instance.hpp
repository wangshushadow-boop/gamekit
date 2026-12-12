#pragma once

#include "definition.hpp"

namespace gamekit::ability {
// 同一能力的所有来源共享独立冷却和充能。
struct AbilityInstance {
    AbilityDefinition definition;
    std::vector<SourceId> sources;
    double cooldown_remaining_s = 0;
    std::uint32_t charges = 0;
    double recharge_remaining_s = 0;
    bool operator==(const AbilityInstance&) const = default;
};
}
