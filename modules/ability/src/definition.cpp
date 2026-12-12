#include "gamekit/ability/definition.hpp"
#include <cmath>

namespace gamekit::ability {
bool AbilityDefinition::valid() const noexcept {
    const auto time = [](double value) { return std::isfinite(value) && value >= 0; };
    if (id.empty() || (required_tags & blocked_tags) || !time(cooldown_s) ||
        !time(shared_cooldown_s) || !time(recharge_s) ||
        bool(cooldown_group) != bool(shared_cooldown_s) || bool(max_charges) != bool(recharge_s)) return false;
    for (std::size_t i = 0; i < costs.size(); ++i) {
        const auto& row = costs[i];
        if (row.resource.empty() || !std::isfinite(row.amount) || row.amount <= 0) return false;
        for (std::size_t j = 0; j < i; ++j)
            if (costs[j].resource == row.resource) return false;
    }
    return true;
}

double AbilityDefinition::cost(std::string_view resource) const noexcept {
    for (const auto& row : costs) if (row.resource == resource) return row.amount;
    return 0;
}

Error AbilityDefinition::check_tags(Tags tags) const noexcept {
    if ((tags & required_tags) != required_tags) return Error::missing_tags;
    if (tags & blocked_tags) return Error::blocked;
    return Error::none;
}
}
