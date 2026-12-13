#pragma once

#include "instance.hpp"
#include <vector>

namespace gamekit::status_effect {
struct EffectSnapshot {
    InstanceId next_id = 1;
    std::vector<EffectInstance> instances;
    bool operator==(const EffectSnapshot&) const = default;
};
}
