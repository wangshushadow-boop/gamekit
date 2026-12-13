#pragma once

#include <cstdint>

namespace gamekit::access_control {
using SubjectId = std::uint64_t;
using ResourceId = std::uint64_t;
using PermissionMask = std::uint32_t;
using Revision = std::uint64_t;

enum class AccessScope : std::uint32_t { public_access, private_access, shared };
enum class Error { none, invalid_argument, duplicate, not_found, denied, stale, full };

constexpr bool allows(PermissionMask available, PermissionMask required) noexcept {
    return required != 0 && (available & required) == required;
}
}
