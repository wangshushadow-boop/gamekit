#pragma once

#include <cstdint>

namespace gamekit::ability {
using SourceId = std::uint64_t;
using Tags = std::uint64_t;
using GroupId = std::uint32_t;

enum class Error {
    none, invalid_argument, not_granted, missing_tags, blocked, insufficient_resource,
    cooldown, shared_cooldown, no_charges, stale
};
}
