#pragma once

#include "types.hpp"
#include <string>
#include <string_view>
#include <vector>

namespace gamekit::ability {
struct AbilityCost {
    std::string resource;
    double amount = 0;
    bool operator==(const AbilityCost&) const = default;
};

struct AbilityDefinition {
    std::string id;
    std::vector<AbilityCost> costs;
    Tags required_tags = 0, blocked_tags = 0;
    double cooldown_s = 0;
    GroupId cooldown_group = 0;
    double shared_cooldown_s = 0;
    std::uint32_t max_charges = 0;
    double recharge_s = 0;

    bool valid() const noexcept;
    double cost(std::string_view resource) const noexcept;
    Error check_tags(Tags tags) const noexcept;
    bool operator==(const AbilityDefinition&) const = default;
};
}
