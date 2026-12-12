#pragma once

#include <cstdint>

namespace gamekit::status_effect {
using EffectId = std::uint32_t;
using InstanceId = std::uint64_t;
using SourceId = std::uint64_t;
using Tags = std::uint64_t;

enum class StackPolicy { independent, refresh, replace, stack };
}
