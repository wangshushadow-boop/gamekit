#pragma once

#include "instance.hpp"
#include <map>

namespace gamekit::ability {
struct AbilitySnapshot {
    std::vector<AbilityInstance> abilities;
    std::map<GroupId, double> shared_cooldowns;
    bool operator==(const AbilitySnapshot&) const = default;
};
}
