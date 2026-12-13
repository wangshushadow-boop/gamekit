#pragma once

#include <cstdint>

namespace gamekit::action {
using ActionId = std::uint32_t;
using Tags = std::uint64_t;
using Priority = std::uint32_t;
using CancelMask = std::uint32_t;

inline constexpr double time_epsilon = 1e-9;

enum class Admission { reject, start, interrupt, buffer };
enum class Conflict { none, occupied, interruptible };
enum class BufferMode { never, on_conflict, when_blocked };
}
