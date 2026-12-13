#pragma once

#include "definition.hpp"

namespace gamekit::status_effect {
struct EffectInstance {
    InstanceId instance_id = 0;
    EffectDefinition definition;
    SourceId source = 0;
    std::uint32_t stacks = 1;
    double remaining_s = 0;
    double until_tick_s = 0;
    bool operator==(const EffectInstance&) const = default;
};
}
