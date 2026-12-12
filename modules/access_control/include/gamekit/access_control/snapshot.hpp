#pragma once

#include "policy.hpp"

namespace gamekit::access_control {
struct AccessSnapshot {
    std::map<ResourceId, AccessPolicy> policies;
    bool operator==(const AccessSnapshot&) const = default;
};
}
