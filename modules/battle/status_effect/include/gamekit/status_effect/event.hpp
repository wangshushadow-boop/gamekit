#pragma once

#include "types.hpp"
#include <vector>

namespace gamekit::status_effect {
enum class EventKind { added, refreshed, replaced, stacked, tick, removed, expired };

struct EffectEvent {
    EventKind kind;
    InstanceId instance_id;
    EffectId effect_id;
    SourceId source;
    std::uint32_t stacks;
    double offset_s; // 相对于本次推进起点
};
using Events = std::vector<EffectEvent>;
}
